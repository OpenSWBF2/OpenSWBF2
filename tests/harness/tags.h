#pragma once
#include "third_party/doctest/doctest.h"
#include "harness/runner.h"

#define TEST_CASE_NAMED(ClassName, PrettyName, Tags) TEST_CASE(PrettyName * doctest::test_suite(Tags))
