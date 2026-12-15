# Review 03 (stream A, finding 6): the sample editor in the app starts no thread of its own. Its decoding and
# audition renders run as the model's background jobs (AppModel::startWorker), which the app waits for on
# exit; a detached std::thread could outlive the window and the model. Fails if app/gui/EditorHost.*
# creates or detaches a thread.
# usage: cmake -DAPP_GUI_DIR=<app/gui> -P check_editor_host_threads.cmake
set(bad "")
foreach(name EditorHost.cpp EditorHost.h)
  file(STRINGS "${APP_GUI_DIR}/${name}" lines)
  set(n 0)
  foreach(line IN LISTS lines)
    math(EXPR n "${n} + 1")
    if(line MATCHES "std::thread *[({a-zA-Z]" OR line MATCHES "\\.detach *\\(" OR line MATCHES "std::jthread")
      string(APPEND bad "${name}:${n}: ${line}\n")
    endif()
  endforeach()
endforeach()
if(bad)
  message(FATAL_ERROR "The sample editor's host starts its own threads:\n${bad}")
endif()
message(STATUS "EditorHost starts no thread of its own")
