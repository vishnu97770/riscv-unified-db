# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

# Add test_smsdia to a generated hart project, once that project has defined its targets.
function(add_smsdia_test)
  add_executable(test_smsdia "${SMSDIA_TEST_SOURCE}" "${CMAKE_SOURCE_DIR}/src/NotificationHandler.cpp")
  target_compile_options(test_smsdia PRIVATE -O0 -g0)
  target_link_libraries(test_smsdia PRIVATE hart libsoftfloat_static Catch2::Catch2WithMain)
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL add_smsdia_test)
