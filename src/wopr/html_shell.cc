/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2026 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#include "html_shell.h"

#include "html_assets.h"

#include "echarts_bundle.h"

#include <cmath>
#include <format>
#include <fstream>
#include <iostream>
#include <random>
#include <system_error>

namespace fs = std::filesystem;

namespace ultra::wopr
{

namespace
{

constexpr std::string_view page_body = R"HTML(
<header>
  <div class="brand">
    <h1><button id="theme-toggle" type="button" aria-label="WOPR Terminal theme" aria-pressed="false">WOPR</button></h1>
    <span id="subtitle"></span>
  </div>
  <div class="controls" id="controls"></div>
</header>
<main>
  <section class="dashboard" id="dashboard"></section>
)HTML";

[[nodiscard]] std::string json_escape(std::string_view input)
{
  std::string out;
  out.reserve(input.size() + 8);

  for (const unsigned char ch : input)
  {
    switch (ch)
    {
    case '\\': out += "\\\\"; break;
    case '"':  out += "\\\""; break;
    case '\b': out += "\\b";  break;
    case '\f': out += "\\f";  break;
    case '\n': out += "\\n";  break;
    case '\r': out += "\\r";  break;
    case '\t': out += "\\t";  break;
    case '<':  out += "\\u003c"; break;
    case '>':  out += "\\u003e"; break;
    case '&':  out += "\\u0026"; break;
    default:
      if (ch < 0x20)
        out += std::format("\\u{:04x}", static_cast<unsigned>(ch));
      else
        out.push_back(static_cast<char>(ch));
      break;
    }
  }

  return out;
}

}  // namespace

void append_json_string(std::string &out, std::string_view value)
{
  out.push_back('"');
  out += json_escape(value);
  out.push_back('"');
}

void append_json_number(std::string &out, double value)
{
  if (!std::isfinite(value))
    out += "null";
  else if (value == 0.0)
    out += "0";
  else
    out += std::format("{}", value);
}

namespace
{

[[nodiscard]] bool is_unreserved_url_char(unsigned char ch) noexcept
{
  return (ch >= '0' && ch <= '9')
      || (ch >= 'A' && ch <= 'Z')
      || (ch >= 'a' && ch <= 'z')
      || ch == '-' || ch == '.' || ch == '_' || ch == '~';
}

[[nodiscard]] std::string encode_url_component(std::string_view input)
{
  std::string out;
  out.reserve(input.size());

  for (const unsigned char ch : input)
  {
    if (is_unreserved_url_char(ch))
      out.push_back(static_cast<char>(ch));
    else
      out += std::format("%{:02X}", static_cast<unsigned>(ch));
  }

  return out;
}

[[nodiscard]] std::string escape_html_attribute(std::string_view input)
{
  std::string out;
  out.reserve(input.size());

  for (const char ch : input)
  {
    switch (ch)
    {
    case '&':  out += "&amp;";  break;
    case '"':  out += "&quot;"; break;
    case '\'': out += "&#39;";  break;
    case '<':  out += "&lt;";   break;
    case '>':  out += "&gt;";   break;
    default:   out.push_back(ch); break;
    }
  }

  return out;
}

[[nodiscard]] std::string companion_script_name(const fs::path &output_path)
{
  const auto stem(output_path.stem().string());
  return (stem.empty() ? "wopr" : stem) + ".echarts.min.js";
}

}  // namespace

std::string build_echarts_html(std::string_view title,
                               std::string_view json_payload,
                               std::string_view extra_html,
                               std::string_view app_js,
                               std::string_view script_source)
{
  const auto echarts(script_source.empty() ? echarts_min_js()
                                          : std::string_view{});

  std::string html;
  html.reserve(2048 + assets::dashboard_css().size() + echarts.size()
               + json_payload.size()
               + extra_html.size() + assets::dashboard_js().size()
               + assets::charts_js().size() + assets::terminal_js().size()
               + app_js.size() + 3);

  html += "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n"
          "<meta charset=\"utf-8\">\n"
          "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
          "<title>";
  html += title;
  html += "</title>\n<style>";
  html += assets::dashboard_css();
  html += "</style>\n</head>\n<body>\n";
  html += page_body;
  html += extra_html;
  html += "</main>\n";
  html += "\n<script id=\"wopr-data\" type=\"application/json\">";
  html += json_payload;
  html += "</script>\n<script";
  if (!script_source.empty())
  {
    html += " src=\"";
    html += escape_html_attribute(encode_url_component(script_source));
    html += '"';
  }
  html += '>';
  html += echarts;
  html += "</script>\n<script>";
  html += assets::charts_js();
  html.push_back('\n');
  html += assets::terminal_js();
  html.push_back('\n');
  html += assets::dashboard_js();
  html.push_back('\n');
  html += app_js;
  html += "</script>\n</body>\n</html>\n";

  return html;
}

bool write_echarts_html(const fs::path &output_path, std::string_view title,
                        std::string_view json_payload,
                        std::string_view extra_html, std::string_view app_js,
                        bool live)
{
  const auto script_name(companion_script_name(output_path));
  const auto script_path(output_path.parent_path() / script_name);

  if (live)
  {
    std::error_code ec;
    if ((!fs::is_regular_file(script_path, ec)
         || fs::file_size(script_path, ec) != echarts_min_js().size())
        && !write_file_atomically(script_path, echarts_min_js()))
      return false;

    return write_file_atomically(output_path, build_echarts_html(
      title, json_payload, extra_html, app_js, script_name));
  }

  if (!write_file_atomically(output_path, build_echarts_html(
        title, json_payload, extra_html, app_js)))
    return false;

  std::error_code ec;
  fs::remove(script_path, ec);
  return true;
}

bool write_file_atomically(const fs::path &output_path,
                           std::string_view content)
{
  // Separate temporary files allow reports to publish a shared script safely.
  std::random_device random;
  auto temp_path(output_path);
  temp_path += std::format(".{:08x}{:08x}.tmp", random(), random());

  {
    std::ofstream out(temp_path, std::ios::binary | std::ios::noreplace);
    if (!out)
    {
      std::cerr << "Cannot open file `" << temp_path << "` for writing.\n";
      return false;
    }

    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out)
    {
      std::cerr << "Failed while writing file `" << temp_path << "`.\n";
      std::error_code ec;
      fs::remove(temp_path, ec);
      return false;
    }
  }

  std::error_code ec;
  fs::rename(temp_path, output_path, ec);
  if (ec)
  {
    std::cerr << "Cannot rename `" << temp_path << "` to `" << output_path
              << "`: " << ec.message() << '\n';
    fs::remove(temp_path, ec);
    return false;
  }

  return true;
}

}  // namespace ultra::wopr
