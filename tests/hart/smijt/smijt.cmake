# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

# Add test_smijt to a generated hart project, once that project has defined its targets.
function(add_smijt_test)
  add_executable(test_smijt "${SMIJT_TEST_SOURCE}" "${CMAKE_SOURCE_DIR}/src/NotificationHandler.cpp")
  target_compile_options(test_smijt PRIVATE -O0 -g0)
  target_link_libraries(test_smijt PRIVATE hart libsoftfloat_static Catch2::Catch2WithMain)
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL add_smijt_test)
