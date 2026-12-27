# Only HTTP, SMTP and IMAP are needed. TLS is supplied by Windows Schannel.
set(vendor "${CMAKE_CURRENT_SOURCE_DIR}/out/vendor")
file(MAKE_DIRECTORY "${vendor}")
file(DOWNLOAD "https://curl.se/download/curl-8.24.0.tar.xz" "${vendor}/curl-8.24.0.tar.xz"
  EXPECTED_HASH SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174 TLS_VERIFY ON TIMEOUT 120)
file(DOWNLOAD "https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp" "${vendor}/json.hpp"
  EXPECTED_HASH SHA256=aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63 TLS_VERIFY ON TIMEOUT 120)
# Pinned original nlohmann/json v3.12.0 MIT notice, retained unchanged for reliable CI.
set(json_license "${CMAKE_CURRENT_SOURCE_DIR}/assets/third_party/nlohmann-json/LICENSE.MIT")
file(SHA256 "${json_license}" json_license_sha256)
if(NOT json_license_sha256 STREQUAL "46a65cffd1ea955132d95a8dd921640714a8d6b537d2e4e482d31145ae95b603")
  message(FATAL_ERROR "nlohmann/json MIT license hash mismatch")
endif()
if(NOT EXISTS "${vendor}/curl-8.24.0/CMakeLists.txt")
  file(ARCHIVE_EXTRACT INPUT "${vendor}/curl-8.24.0.tar.xz" DESTINATION "${vendor}")
endif()
configure_file("${json_license}" "${CMAKE_CURRENT_BINARY_DIR}/JSON-LICENSE.txt" COPYONLY)
configure_file("${vendor}/curl-8.24.0/COPYING" "${CMAKE_CURRENT_BINARY_DIR}/Curl-LICENSE.txt" COPYONLY)
function(glass_transport)
  enable_language(C)
  foreach(opt BUILD_SHARED_LIBS BUILD_CURL_EXE CURL_USE_OPENSSL CURL_USE_LIBPSL CURL_USE_LIBSSH2
      CURL_USE_PKGCONFIG CURL_ENABLE_EXPORT_TARGET CURL_ZLIB CURL_BROTLI CURL_ZSTD USE_NGHTTP2
      BUILD_TESTING BUILD_EXAMPLES BUILD_LIBCURL_DOCS BUILD_MISC_DOCS USE_LIBIDN2 ENABLE_CURL_MANUAL)
    set(${opt} OFF CACHE BOOL "" FORCE)
  endforeach()
  foreach(opt BUILD_STATIC_LIBS CURL_USE_SCHANNEL CURL_STATIC_CRT CURL_DISABLE_INSTALL USE_WIN32_IDN)
    set(${opt} ON CACHE BOOL "" FORCE)
  endforeach()
  foreach(protocol FTP POP3 LDAP LDAPS DICT TELNET TFTP RTSP FILE GOPHER IPFS SMB MQTT WEBSOCKETS
          NETRC COOKIES DOH ALTSVC KERBEROS_AUTH NEGOTIATE_AUTH AWS)
    set(CURL_DISABLE_${protocol} ON CACHE BOOL "" FORCE)
  endforeach()
  add_subdirectory("${vendor}/curl-8.24.0" transport EXCLUDE_FROM_ALL)
  target_compile_options(libcurl_static PRIVATE /guard:cf)
endfunction()
glass_transport()
