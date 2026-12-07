# Unix common files shared by GTK, GTK4, Motif, Qt, EFL on Unix platforms

set(IUP_UNIX_COMMON_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_notify.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_singleinstance.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_secret.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_keepawake.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_sharedlg.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_location.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_sensor.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_hotkey.c"
)

if(NOT IUP_BACKEND MATCHES "^qt" AND NOT IUP_BACKEND STREQUAL "qml")
  list(APPEND IUP_UNIX_COMMON_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_info.c"
  )
endif()

if(IUP_BACKEND STREQUAL "motif" OR IUP_BACKEND STREQUAL "fltk")
  list(APPEND IUP_UNIX_COMMON_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_thread.c"
  )
endif()

if(NOT IUP_BACKEND MATCHES "^qt" AND NOT IUP_BACKEND STREQUAL "qml")
  list(APPEND IUP_UNIX_COMMON_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_help.c"
  )
endif()

if(NOT IUP_BACKEND MATCHES "^qt")
  list(APPEND IUP_UNIX_COMMON_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/unix/iupunix_portal.c"
  )
endif()
