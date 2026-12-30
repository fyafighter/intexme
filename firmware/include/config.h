// Pins, from ASSEMBLY_GUIDE.md. All must be below GPIO32.
// If the page says it can't read the panel, CLK and DATA may be swapped in your
// cable: swap the two numbers here.
#pragma once
constexpr int PIN_CLK = 19;
constexpr int PIN_DATA = 22;
constexpr int PIN_LATCH = 23;
constexpr char HOSTNAME[] = "spa-restart";
