/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2024 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#include "kernel/search_log.h"

namespace
{

[[nodiscard]] std::filesystem::path resolve_path(
  const std::filesystem::path &dir, const std::filesystem::path &p)
{
  return p.is_absolute() ? p : dir / p;
}

[[nodiscard]] bool write_stream(std::ostream &os, std::string_view data)
{
  os.write(data.data(), static_cast<std::streamsize>(data.size()));
  os.flush();
  return static_cast<bool>(os);
}

}  // namespace

namespace ultra
{

search_log::sink::sink(std::filesystem::path p)
  : target_(p.empty() ? target_t{} : target_t{file_target{std::move(p)}})
{
}

///
/// Returns the configured file path, if this sink targets a file.
///
/// \return pointer to the stored path, or `nullptr` for non-file sinks
///
const std::filesystem::path *search_log::sink::path() const noexcept
{
  const auto *ft(std::get_if<file_target>(&target_));
  return ft ? &ft->path : nullptr;
}

///
/// Appends `data` to the sink, lazily opening a file in append mode.
///
/// \param[in] dir  base directory prepended to relative file paths
/// \param[in] data text chunk to append
/// \return         `true` on success (or when the sink is empty)
///
bool search_log::sink::write_append(const std::filesystem::path &dir,
                                    std::string_view data)
{
  return std::visit(
    [&dir, data](auto &dst) -> bool
    {
      using T = std::decay_t<decltype(dst)>;

      if constexpr (std::is_same_v<T, std::monostate>)
        return true;
      else if constexpr (std::is_same_v<T, file_target>)
      {
        if (!dst.owned_file)
        {
          const auto full_path(resolve_path(dir, dst.path));
          auto file(std::make_unique<std::ofstream>(full_path,
                                                    std::ios_base::app));
          if (!file->is_open())
          {
            ultraWARNING("Cannot open log file {}", full_path.string());
            return false;
          }

          dst.owned_file = std::move(file);
        }

        return write_stream(*dst.owned_file, data);
      }
      else if constexpr (std::is_same_v<T, std::ostream *>)
        return write_stream(*dst, data);
      else if constexpr (std::is_same_v<T, std::string *>)
      {
        dst->append(data);
        return true;
      }
    }, target_);
}

///
/// Writes `data` to the sink, replacing file or string buffer contents.
///
/// \param[in] dir  base directory prepended to relative file paths
/// \param[in] data complete payload to write
/// \return         `true` on success (or when the sink is empty)
///
bool search_log::sink::write_replace(const std::filesystem::path &dir,
                                     std::string_view data) const
{
  return std::visit(
    [&dir, data](const auto &dst) -> bool
    {
      using T = std::decay_t<decltype(dst)>;

      if constexpr (std::is_same_v<T, std::monostate>)
        return true;
      else if constexpr (std::is_same_v<T, file_target>)
      {
        const auto full_path(resolve_path(dir, dst.path));
        std::ofstream out(full_path, std::ios::binary);
        if (!out)
        {
          ultraWARNING("Cannot open file {}", full_path.string());
          return false;
        }

        return write_stream(out, data);
      }
      else if constexpr (std::is_same_v<T, std::ostream *>)
        return write_stream(*dst, data);
      else if constexpr (std::is_same_v<T, std::string *>)
      {
        dst->assign(data);
        return true;
      }
    }, target_);
}

///
/// Validates the sink target.
///
/// \param[in] name human-readable sink name used in diagnostic messages
/// \return         `true` if the sink target is valid
///
bool search_log::sink::is_valid(std::string_view name) const
{
  return std::visit(
    [name](const auto &dst) -> bool
    {
      using T = std::decay_t<decltype(dst)>;

      if constexpr (std::is_same_v<T, std::monostate>)
        return true;
      else if constexpr (std::is_same_v<T, file_target>)
      {
        if (!dst.path.has_filename())
        {
          ultraERROR("`{}` must specify a file ({})", name, dst.path.string());
          return false;
        }

        return true;
      }
      else if constexpr (std::is_same_v<T, std::ostream *>)
      {
        if (!*dst)
        {
          ultraERROR("`{}` stream is not in a valid state", name);
          return false;
        }

        return true;
      }
      else if constexpr (std::is_same_v<T, std::string *>)
      {
        // `sink(std::string *)` collapses `nullptr` to `std::monostate` so
        // `dst` cannot be null.
        return true;
      }
    }, target_);
}

std::filesystem::path dynamic_from_basename(const std::string &basename)
{
  return std::filesystem::path(basename).filename()
         .replace_extension(search_log::default_dynamic_file);
}

std::filesystem::path layers_from_basename(const std::string &basename)
{
  return std::filesystem::path(basename).filename()
         .replace_extension(search_log::default_layers_file);
}

std::filesystem::path population_from_basename(const std::string &basename)
{
  return std::filesystem::path(basename).filename()
         .replace_extension(search_log::default_population_file);
}

std::filesystem::path summary_from_basename(std::filesystem::path basename)
{
  return basename.replace_extension(search_log::default_summary_file);
}

std::filesystem::path basename_from_summary(std::filesystem::path summary)
{
  using namespace std::string_literals;

  const std::string suffix("."s + search_log::default_summary_file);
  const auto filename(summary.filename().string());

  Expects(filename.ends_with(suffix));

  auto base(filename.substr(0, filename.size() - suffix.size()));
  summary.replace_filename(base + ".csv");

  return summary;
}

///
/// \return `true` if the object passes the internal consistency check
///
bool search_log::is_valid() const
{
  if (base_dir.has_filename())
  {
    ultraERROR("Wrong base directory for search logs (contains the file `{}"
               "` instead of a directory)", base_dir.string());
    return false;
  }

  return dynamic.is_valid("dynamic") && population.is_valid("population")
         && layers.is_valid("layers") && summary.is_valid("summary");
}

}  // namespace ultra
