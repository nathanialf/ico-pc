# rd_fixture_list_props.cmake: a list line's own properties and words, for the
# -P test scripts that replay the committed fixtures (rd_fixture_helpers.cmake,
# included first; docs/port/TESTING_FIXTURES.md, "A list's own properties").
#
# A fixture declares what it carries (expect=).  What one test's settings make
# of a fixture another package owns (the glow's plan of a shadow fixture, its
# chains, its pastes) is declared on the test's own list line instead, as the
# same QUANTITY OP VALUE words after the name, so a second package never
# rewrites a fixture file the first one pinned.
#
#   rd_fixture_list_props(NAME)
#       the words after NAME on its list line (RDFX_FIELDS_<NAME>,
#       rd_fixture_list) that are QUANTITY OP VALUE join the fixture's own
#       declared properties for every later rd_fixture_require of NAME.  Call
#       it once a fixture, after rd_fixture_list and before the first
#       rd_fixture_require.  A macro: it sets RDFX_PROPS_<NAME> in the
#       script's scope, which rd_fixture_require reads
#   rd_fixture_list_word(NAME WORD OUT)
#       OUT TRUE when the line of NAME holds WORD as a word of its own (a
#       test's switch for that fixture, e.g. nocull)
#   rd_fixture_gate_outside(NAME SETTING DRC DIFF STATE ERROR)
#       a form held to a picture gate (tools/png_dirs_diff.py --gate: DRC its
#       exit, DIFF its output) on NAME at the test's SETTING, against the
#       line's word outside:SETTING:LEVELS:WIDE:FAILING, the recorded state
#       of a fixture where the form is outside the gate (the reason its unit
#       is off by default): the largest channel difference at most LEVELS,
#       the most wide pixels in an image at most WIDE, at most FAILING images
#       failing the gate.  STATE: holds, outside (recorded, within its
#       bound), or with ERROR set: unrecorded, worse, within or unread (no
#       gate line); ERROR "" or the failure's text:
#         - no word, the gate fails: outside the gate on a fixture that holds;
#         - the word, the gate fails beyond the bound: worse than recorded;
#         - the word, the gate holds: the fixture is to be moved to those
#           that hold (the word taken off its line) and the unit's default
#           reconsidered.
function(rd_fixture_gate_outside name setting drc diff stateVar errVar)
  set(rec "")
  string(REGEX REPLACE "[ \t]+" ";" words "${RDFX_FIELDS_${name}}")
  foreach(w IN LISTS words)
    if(w MATCHES "^outside:${setting}:([0-9]+):([0-9]+):([0-9]+)$")
      set(rec "${CMAKE_MATCH_1};${CMAKE_MATCH_2};${CMAKE_MATCH_3}")
    endif()
  endforeach()
  set(sumRe "png_dirs_diff: gate [^:\n]*: [0-9]+ images, [0-9]+ identical, [0-9]+ within the gate, ([0-9]+) fail it, [0-9]+ pixels differ, the largest channel difference ([0-9]+), the most wide pixels in an image ([0-9]+)")
  if(NOT diff MATCHES "${sumRe}")
    set(${stateVar} "unread" PARENT_SCOPE)
    set(${errVar} "no png_dirs_diff gate line (exit ${drc}):\n${diff}" PARENT_SCOPE)
    return()
  endif()
  set(failing "${CMAKE_MATCH_1}")
  set(levels "${CMAKE_MATCH_2}")
  set(wide "${CMAKE_MATCH_3}")
  # an image in one folder alone or of another size ("NAME: gate fails (REASON)", no class) is
  # no measured difference: never within a recorded bound
  if(diff MATCHES "(^|\n)[^ \n]+: gate fails \\(")
    set(${stateVar} "unread" PARENT_SCOPE)
    set(${errVar} "an image in one folder alone or not comparable (exit ${drc})" PARENT_SCOPE)
    return()
  endif()
  set(measured "the largest channel difference ${levels}, the most wide pixels in an image ${wide}, ${failing} images failing")
  if(rec STREQUAL "")
    set(${stateVar} "holds" PARENT_SCOPE)
    set(${errVar} "" PARENT_SCOPE)
    if(NOT drc EQUAL 0)
      set(${stateVar} "unrecorded" PARENT_SCOPE)
      set(${errVar} "outside the gate on a fixture recorded as holding it (no outside:${setting}: word on its list line): ${measured}" PARENT_SCOPE)
    endif()
    return()
  endif()
  list(GET rec 0 recLevels)
  list(GET rec 1 recWide)
  list(GET rec 2 recFailing)
  set(bound "recorded outside:${setting}:${recLevels}:${recWide}:${recFailing}")
  if(drc EQUAL 0)
    set(${stateVar} "within" PARENT_SCOPE)
    set(${errVar} "now within the gate where the list records it outside (${bound}; measured ${measured}): the form holds its gate here, so take the outside:${setting}: word off the fixture's list line (it joins the fixtures that hold) and reconsider the unit's default, off for this reason" PARENT_SCOPE)
  elseif(levels GREATER recLevels OR wide GREATER recWide OR failing GREATER recFailing)
    set(${stateVar} "worse" PARENT_SCOPE)
    set(${errVar} "outside the gate beyond its recorded bound (${bound}; measured ${measured})" PARENT_SCOPE)
  else()
    set(${stateVar} "outside" PARENT_SCOPE)
    set(${errVar} "" PARENT_SCOPE)
  endif()
endfunction()

macro(rd_fixture_list_props _rdlp_name)
  execute_process(COMMAND "${FIXTURE_TOOL}" props "${FIXTURES}/${_rdlp_name}.rdfix"
                  RESULT_VARIABLE _rdlp_rc OUTPUT_VARIABLE _rdlp_o ERROR_VARIABLE _rdlp_e)
  if(NOT _rdlp_rc EQUAL 0)
    message(FATAL_ERROR "${_rdlp_name}: cannot read its properties (exit ${_rdlp_rc}): ${_rdlp_e}")
  endif()
  string(REGEX REPLACE "\n$" "" _rdlp_o "${_rdlp_o}")
  string(REPLACE "\n" ";" _rdlp_o "${_rdlp_o}")
  string(REGEX REPLACE "[ \t]+" ";" _rdlp_w "${RDFX_FIELDS_${_rdlp_name}}")
  foreach(_rdlp_p IN LISTS _rdlp_w)
    if(_rdlp_p MATCHES "^([a-z0-9_]+)(>=|<=|!=|>|<|=)(.+)$")
      # the line's word for a quantity replaces the fixture's own (one test's
      # settings, e.g. the cull off, may change what the fixture shows)
      set(_rdlp_q "${CMAKE_MATCH_1}")
      set(_rdlp_keep "")
      foreach(_rdlp_old IN LISTS _rdlp_o)
        if(NOT _rdlp_old MATCHES "^${_rdlp_q}(>=|<=|!=|>|<|=)")
          list(APPEND _rdlp_keep "${_rdlp_old}")
        endif()
      endforeach()
      set(_rdlp_o "${_rdlp_keep}")
      list(APPEND _rdlp_o "${_rdlp_p}")
    endif()
  endforeach()
  set(RDFX_PROPS_${_rdlp_name} "${_rdlp_o}")
endmacro()

function(rd_fixture_list_word name word outVar)
  string(REGEX REPLACE "[ \t]+" ";" words "${RDFX_FIELDS_${name}}")
  list(FIND words "${word}" at)
  if(at LESS 0)
    set(${outVar} FALSE PARENT_SCOPE)
  else()
    set(${outVar} TRUE PARENT_SCOPE)
  endif()
endfunction()
