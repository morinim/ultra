set(out
  "// Generated from WOPR assets. Do not edit.\n#include \"html_assets.h\"\n\nnamespace ultra::wopr::assets\n{\n")

foreach(asset IN LISTS ASSETS)
  get_filename_component(name "${asset}" NAME)
  get_filename_component(ext "${asset}" EXT)
  file(READ "${ASSET_DIR}/${asset}" text_content)
  string(TOLOWER "${text_content}" lower_content)
  if(ext STREQUAL ".js")
    string(FIND "${lower_content}" "</script" close_tag)
    if(NOT close_tag EQUAL -1)
      message(FATAL_ERROR "Closing </script tag occurs in ${asset}")
    endif()
  elseif(ext STREQUAL ".css")
    string(FIND "${lower_content}" "</style" close_tag)
    if(NOT close_tag EQUAL -1)
      message(FATAL_ERROR "Closing </style tag occurs in ${asset}")
    endif()
  endif()

  file(READ "${ASSET_DIR}/${asset}" hex_data HEX)
  string(REPLACE "." "_" fn_name "${name}")
  if(hex_data STREQUAL "")
    string(APPEND out
      "\nstd::string_view ${fn_name}() noexcept\n{\n"
      "  return {};\n}\n")
  else()
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," c_bytes "${hex_data}")
    string(REGEX REPLACE "(.{80})" "\\1\n" c_bytes_wrapped "${c_bytes}")
    string(APPEND out
      "\nstd::string_view ${fn_name}() noexcept\n{\n"
      "  static constexpr unsigned char data[] = {\n"
      "${c_bytes_wrapped}\n"
      "  };\n"
      "  return {reinterpret_cast<const char *>(data), sizeof(data)};\n"
      "}\n")
  endif()
endforeach()

string(APPEND out "\n}  // namespace ultra::wopr::assets\n")
file(WRITE "${OUTPUT}" "${out}")
