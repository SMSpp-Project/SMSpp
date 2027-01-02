# SMS++

[![Pipeline](https://gitlab.com/smspp/smspp/badges/develop/pipeline.svg)](https://gitlab.com/smspp/smspp/-/pipelines?ref=develop)
[![Release](https://gitlab.com/smspp/smspp/-/badges/release.svg)](https://gitlab.com/smspp/smspp/-/releases)
[![Doxygen](https://img.shields.io/badge/docs-Doxygen-blue)](https://smspp.gitlab.io/smspp-project/)
[![Sphinx](https://img.shields.io/badge/docs-Sphinx-blue)](https://smspp.gitlab.io/smspp-project/sphinx/api/SMSpp/index.html)
[![Manual](https://img.shields.io/badge/docs-Manual-blue)](https://smspp.gitlab.io/smspp-project/manual/)
[![C++ Standard](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![License: LGPL v3](https://img.shields.io/badge/License-LGPL_v3-blue.svg)](https://www.gnu.org/licenses/lgpl-3.0)
[![Platforms](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey)](https://github.com/SMSpp-Project/smspp-project/actions/workflows/platforms.yml)

![To boldly model (and solve) what no one has modeled (and solved) before](doxygen/SMSpp_logo_mid_noback.png)

SMS++ is a set of C++ classes intended to provide a system for modeling
complex, block-structured mathematical models (in particular, but not
exclusively, single-real-objective optimization problems), and solving them
via sophisticated, structure-exploiting algorithms (in particular, but not
exclusively, decomposition approaches and structured Interior-Point methods).

For further information on the SMS++ Project and the SMS++ core library,
you can see:

- The [SMS++ Project website](https://smspp.gitlab.io/)

- The [SMS++ API reference](https://smspp.gitlab.io/smspp-project/)

- The [SMS++ Project Wiki](https://gitlab.com/smspp/smspp-project/-/wikis/home)

> **Note:** This is the repository of the *SMS++ core library*.
> If you are looking for the *SMS++ Project* repository, you will find it
> [here](https://gitlab.com/smspp/smspp-project).


## Getting started

These instructions will let you build and install SMS++ on your system.
If you encounter issues, see the [troubleshooting
section](https://gitlab.com/smspp/smspp-project/-/wikis/Troubleshooting).


The core also comes ready-made: on Ubuntu as `libsmspp-dev`, in vcpkg as
`smspp[core]`, and in the other channels that the [installation
guide](https://gitlab.com/smspp/smspp-project/-/wikis/Installing-SMS++) of
SMS++ lists. What follows is about building it yourself.

### Requirements

- [Boost](https://www.boost.org)

- [Eigen](http://eigen.tuxfamily.org)

- [netCDF-C++](https://www.unidata.ucar.edu/software/netcdf)

`tools/install_core_deps.sh` (since SMS++ 0.9.0) installs them by the
package manager of the toolchain (those of the system with `--system`), as
the records of role `core` of `packages.tsv` of the umbrella say; the
installation scripts of the umbrella call it first, and on Windows vcpkg
builds them when SMS++ is configured.

For further details on software dependencies, see [this
page](https://smspp.gitlab.io/smspp-project/latest/manual/install/Building-the-dependencies.html).
If you can't or won't install the required libraries, you will need to specify
their custom path, see [here](https://gitlab.com/smspp/smspp-project/-/wikis/Customize-the-configuration).


### Build and install with CMake

Configure and build the library with:

```sh
mkdir build
cd build
cmake ..
cmake --build .
```

Some configuration options are available, see
[here](https://gitlab.com/smspp/smspp-project/-/wikis/Customize-the-configuration).

Optionally, install the library in the system with:

```sh
cmake --install .
```

The core installs with it the map of the classes of the modules of SMS++
(`lib/smspp-classes.tsv`) and `lib/channels.tsv`: a program that asks for a
class of a module that is not there is told which module has it and how to
get it, and with the environment variable `SMSpp_RESOLVE=on`, in the build
tree of the umbrella or in the installation of its `INSTALL.sh`, the core
builds the module itself (since SMS++ 0.9.0) [see `SMSpp_resolve_class()`
in `SMSFactory.h`, and section 18.8 of the User Manual].

### Usage with CMake

After the library is built, you can use it in your CMake project with:

```cmake
find_package(SMS++)
target_link_libraries(<my_target> SMS++::SMS++)
```

### The C++20 module

With CMake the library can also be built as the C++20 module `smspp`, so
that a source file writes `import smspp;` in place of the `#include` of the
headers. The module needs CMake 3.28 or later, the Ninja (or Visual
Studio) generator and a compiler that scans the dependencies of the modules
and accepts the headers of Eigen and Boost in a module: Clang 16 or later,
with `clang-scan-deps` (which Debian and Ubuntu ship in `clang-tools`).
GCC, up to 15 at least, refuses the entities of internal linkage (e.g.,
`Eigen::Dynamic`) that those headers expose to the templates of a module.
Whether the toolchain can do it is told at configure time by a small module
and a unit that imports it [see `cmake/CheckModule.cmake`]: unless the
option `SMSpp_BUILD_MODULE` is given, the module is built wherever they
build, and left out with a generator that does not build modules (e.g.,
Unix Makefiles). MSVC 19.34 or later passes that check, but then stops
with an internal error (C1001) on the interfaces of the module, hence
`INSTALL.ps1` configures with `-DSMSpp_BUILD_MODULE=OFF`, and so has to
whoever configures with MSVC by hand. With Clang, e.g.:

```sh
cmake -G Ninja -DCMAKE_CXX_COMPILER=clang++ ..
cmake --build .
```

`-DSMSpp_BUILD_MODULE=OFF` leaves it out; where something is missing, a
`-DSMSpp_BUILD_MODULE=ON` is turned off with a warning that says why, and
the library is built as without it.

and a CMake project uses it with:

```cmake
find_package(SMS++)
target_link_libraries(<my_target> SMS++::SMS++_module)
```

Every other SMS++ module has a C++20 module of its own, built with the same
option: `smspp.ucblock`, `smspp.milpsolver` and so on (the name of the
module in lowercase), as the target `SMS++::<module>_module`, which
re-exports the modules of those it depends on, `smspp` in the end.

A module does not export macros, so a file that uses those of the factory
(`SMSFactory.h`) still includes that header.

The makefiles build the modules too, with clang++ 16 or later, but only on
request, when `SMSppMOD` is not empty:

```sh
make SMSppMOD=1
```

All the module files go to `obj/` of the core, and a source that imports a
module is compiled with the `*INC` of the makefiles as usual
[see `lib/makefile-mod`]; `test/makefile-Module` builds the test that
imports `smspp`.

### Running the tests with CMake

Some unit tests will be built with the library. Launch `ctest` from
the build directory to run them. To disable them, set the option
`BUILD_TESTING` to `OFF`.

> **Note:**
> The test `AbstractPath_test` may take 10 minutes or more.

### Build and install with makefiles

Carefully hand-crafted makefiles have also been developed for those unwilling
to use CMake. Makefiles build the executable in-source (in the same directory
tree where the code is) as opposed to out-of-source (in the copy of the
directory tree constructed in the build/ folder) and therefore it is more
convenient when having to recompile often, such as when developing/debugging
a new module, as opposed to the compile-and-forget usage envisioned by CMake.

A makefile for building the "core" SMS++ library is available in

```sh
SMS++/lib/makefile-lib
```

The makefile allow to choose the compiler name and the optimization/debug,
and builds the `lib/libSMS++` library that can be linked upon. This is
useful for compile-and-forget of a stable version of the "core" SMS++
library. Alternatively, the

```sh
SMS++/lib/makefile-inc
```

file is provided for allowing external makefiles to ensure that the library
is up-to-date, which is useful in case one is actually developing it. Each
executable using SMS++ will necessarily have to include one of those for
the "core" SMS++, plus that of the other modules required to model and solve
some specific optimization problems (the "core" SMS++ itself does not provide
a ton of useful `:Block` and `:Solver`, but it does provide the "plumbing"
for developing problem-specific ones). In fact, typically the makefiles for
the other modules already include those for the "core" SMS++ (but there is
a difference between `makefile-c` and `makefile-s`, check the individual
modules) so that one does not have to do it at the level of the "main
makefile". The simplest way to learn how to use it is to check e.g. the
makefiles of the modules in the [System Test
repository](https://gitlab.com/smspp/tests). The makefiles in turn
recursively include all the required other makefiles, hence one should
only need to edit the "main makefile" for compilation type (C++ compiler
and its options) and it all should be good to go. In case some of the
external libraries are not at their default location, it should only be
necessary to create the `../extlib/makefile-paths` out of the
`extlib/makefile-default-paths-*` for your OS `*` and edit the relevant
bits (commenting out all the rest).

By default the makefiles put the objects of the "core" SMS++ in
`obj/libSMS++.so` (`.dylib` on macOS, `.dll` on Windows), and those of each
other module in its own shared library, as CMake does: a program linked by
the `*OBJ` and the `*LIB` of the makefiles finds them at run time by their
`-rpath`, and on Windows, which has none, if their directories are on the
`PATH`. With

```sh
make SMSppSTATIC=1
```

the objects are linked as they are, and
`lib/makefile-lib` archives `lib/libSMS++.a` anyway [see
`lib/makefile-shared`].

Check the [SMS++ installation wiki](https://gitlab.com/smspp/smspp-project/-/wikis/Customize-the-configuration#location-of-external-libraries)
for further details.


## Tests

The [test](test) folder contains unit testers for several core components, such
as `AbstractBlock`, `AbstractPath`, `ColVariable`, `Function`, `LinearFunction`
and `QuadFunction`.


## Getting help

If you need support, you want to submit bugs or propose a new feature, you can
[open a new issue](https://gitlab.com/smspp/smspp/-/issues/new).


## Contributing

Please read [CONTRIBUTING.md](CONTRIBUTING.md) for details on our code of
conduct, and the process for submitting merge requests to us.

## Authors

### Current Lead Authors

- **Antonio Frangioni**  
  Dipartimento di Informatica  
  Università di Pisa

- **Donato Meoli**  
  Dipartimento di Informatica  
  Università di Pisa

### Previous Lead Authors and Contributors

- **Rafael Durbano Lobato**  
  Dipartimento di Informatica  
  Università di Pisa

- **Niccolò Iardella**  
  Dipartimento di Informatica  
  Università di Pisa

- **Kostas Tavlaridis-Gyparakis**  
  Dipartimento di Informatica  
  Università di Pisa


## License

This code is provided free of charge under the [GNU Lesser General Public
License version 3.0](https://opensource.org/licenses/lgpl-3.0.html) -
see the [LICENSE](LICENSE) file for details.


## Disclaimer

The code is currently provided free of charge under an open-source license.
As such, it is provided "*as is*", without any explicit or implicit warranty
that it will properly behave or it will suit your needs. The Authors of
the code cannot be considered liable, either directly or indirectly, for
any damage or loss that anybody could suffer for having used it. More
details about the non-warranty attached to this code are available in the
license description file.


## Acknowledgements

For a list of contributions to the development of this module, see the
corresponding section in the
[SMS++ umbrella project](https://gitlab.com/smspp/smspp-project)
