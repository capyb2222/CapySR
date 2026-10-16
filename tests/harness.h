#pragma once

namespace testing {
void check(bool ok, const char* what);
int failures();
int checks();
}

void runGameTests();
void runHttpTests();
void runFlowTests();
