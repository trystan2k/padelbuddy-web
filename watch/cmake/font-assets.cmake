# Barlow Semi Condensed (SIL OFL) from google/fonts at a pinned revision.
#
# A file already in DEST_DIR is reused only when its SHA-256 matches the lock; otherwise
# it is downloaded and verified. So a reconfigure after one successful run needs no
# network (CMake's file(DOWNLOAD ... EXPECTED_HASH) skips a verified file), and a
# corrupt or missing file is never trusted.
#
# Script mode (used by tests):
#   cmake -DLOCK=<fonts.lock.json> -DDEST=<dir> [-DBASE_URL=<url>] -P font-assets.cmake

function(padel_fetch_font_assets LOCK_FILE DEST_DIR BASE_URL)
  file(READ "${LOCK_FILE}" lock)
  string(JSON revision GET "${lock}" source revision)
  string(JSON directory GET "${lock}" source directory)
  string(JSON count LENGTH "${lock}" files)
  math(EXPR last "${count} - 1")
  foreach(i RANGE ${last})
    string(JSON name MEMBER "${lock}" files ${i})
    string(JSON sha GET "${lock}" files "${name}")
    file(DOWNLOAD "${BASE_URL}/${revision}/${directory}/${name}" "${DEST_DIR}/${name}"
      EXPECTED_HASH SHA256=${sha}
      TLS_VERIFY ON
      STATUS status)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
      message(FATAL_ERROR "Font asset ${name} is missing or does not match its pinned SHA-256: ${status}")
    endif()
  endforeach()
endfunction()

if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
  if(NOT BASE_URL)
    set(BASE_URL "https://raw.githubusercontent.com/google/fonts")
  endif()
  padel_fetch_font_assets("${LOCK}" "${DEST}" "${BASE_URL}")
endif()
