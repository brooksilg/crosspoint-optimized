add_executable(adaptive_aa_policy_test
  AdaptiveAaPolicyTest.cpp
)

target_link_libraries(adaptive_aa_policy_test PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

target_include_directories(adaptive_aa_policy_test PRIVATE
  ${REPO_ROOT}/src
)

gtest_discover_tests(adaptive_aa_policy_test)
