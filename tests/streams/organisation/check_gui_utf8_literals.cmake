# Fails if Stream B's GUI code hands a string literal holding UTF-8 escapes (\xC2\xB7, \xE2\x80\xA6, ...)
# to juce::String in a way that reads it as ASCII. juce::String's const char* constructor (and so
# `"..." + juce::String`, an implicit conversion in drawText ("..."), addItem (1, "...") or setText ("..."),
# and `juce::String s = "...";`) treats every byte as a character, so "counting\xE2\x80\xA6" is drawn as
# mojibake and a debug build asserts. Safe forms: juce::String::fromUTF8 ("..."), juce::CharPointer_UTF8 ("..."),
# a std::string, or a literal on the right of `juce::String +` or `+=` (both read UTF-8).
# A source check rather than a rendering test: the text is drawn in paint(), not held in a component.
# usage: cmake -DGUI_DIR=<app/gui> -P check_gui_utf8_literals.cmake
set(sources "${GUI_DIR}/Organisation.cpp" "${GUI_DIR}/Organisation.h")
set(esc "\\\\x[89A-Fa-f][0-9A-Fa-f]")
set(bad "")
foreach(f IN LISTS sources)
  if(NOT EXISTS "${f}")
    message(FATAL_ERROR "Missing source to check: ${f}")
  endif()
  get_filename_component(name "${f}" NAME)
  file(READ "${f}" content)
  # One list element per line: keep semicolons and brackets from splitting or joining lines.
  string(REPLACE ";" "<semicolon>" content "${content}")
  string(REPLACE "[" "<lbracket>" content "${content}")
  string(REPLACE "]" "<rbracket>" content "${content}")
  string(REPLACE "\n" ";" lines "${content}")
  set(n 0)
  foreach(line IN LISTS lines)
    math(EXPR n "${n} + 1")
    if(NOT line MATCHES "${esc}")
      continue()
    endif()
    string(REGEX REPLACE "^ *//.*" "" code "${line}")
    string(REGEX REPLACE "(fromUTF8|CharPointer_UTF8|std::string) *\\( *\"[^\"]*\"" "SAFE" code "${code}")
    if(code MATCHES "(drawText|drawFittedText|drawSingleLineText|setText|setButtonText|setTooltip|setTitle|addItem|addSectionHeader|juce::String) *\\([^\"()]*\"[^\"]*${esc}"
       OR code MATCHES "\"[^\"]*${esc}[^\"]*\" *\\+ *(juce::String|utf8|plural) *\\("
       OR code MATCHES "juce::String +[A-Za-z_][A-Za-z0-9_]* *= *\"[^\"]*${esc}")
      string(REPLACE "<semicolon>" ";" shown "${line}")
      string(REPLACE "<lbracket>" "[" shown "${shown}")
      string(REPLACE "<rbracket>" "]" shown "${shown}")
      string(STRIP "${shown}" shown)
      string(APPEND bad "${name}:${n}: ${shown}\n")
    endif()
  endforeach()
endforeach()
if(bad)
  message(FATAL_ERROR "UTF-8 literals read as ASCII by juce::String (wrap them in juce::String::fromUTF8):\n${bad}")
endif()
message(STATUS "No UTF-8 literal is read as ASCII in Stream B's GUI")
