#pragma once

// The names of C++ functions and objects as the Itanium C++ ABI mangles them (cpp11 and cl6x alike write it for the
// C6747), read back into C++ for the debugger's shell (sim6747 1.16, vm6747 1.11; the full-scale audit's D16): the
// call stack says twice(int) and Rect::area() const where it said _ZL5twicei and _ZNK4Rect4areaEv. A small reader of
// its own - White's demangle_win.cpp reads Microsoft's scheme, a different one. vm6747's src\Demangle.* is this file,
// copied.

#include <string>
#include <vector>

namespace dbg {

// A mangled name (_Z...) as c++filt writes it, but for a template function's return type, which is left out:
//   _ZL5twicei -> twice(int)    _ZNK4Rect4areaEv -> Rect::area() const    _ZN3geo5depthE -> geo::depth
//   _Z7biggestIiET_RKSt6vectorIS0_St9allocatorIS0_EE -> biggest<int>(std::vector<int, std::allocator<int> > const&)
// A name that is not mangled - main, a C function, a label - or one this does not read comes back as it is.
std::string demangle(const std::string &name);

// Of a mangled function, each parameter's kind in order: true for a reference (& or &&), false for anything else.
// False when the name is not a function's mangled name this reads; a function of no parameters gives an empty list.
bool referenceParameters(const std::string &name, std::vector<bool> &references);

}  // namespace dbg
