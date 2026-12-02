#pragma once

namespace c6x {
// sim6747 --run: argv[0] is the option itself.
int runMain(int argc, char **argv);
// --run's usage, for its own --help and sim6747's.
const char *runUsage();
}
