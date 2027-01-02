# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- `C05FunctionBlock`, the common base of the `C05Function` that are also a
  `Block` with an inner `Block` solved by an inner `Solver`, which owns
  that `Solver` and always registers it itself: it is given either a
  `BlockSolverConfig`, of which it keeps a copy
  (`set_inner_BlockSolverConfig()`), or a `Solver` already built
  (`set_inner_Solver()`), both returning a ticket with which
  `reset_inner_BlockSolverConfig()` takes back only what is still current;
  the `Solver` is registered at the first `compute()` or by
  `attach_inner_Solver()`, an attach that fails leaves nothing registered,
  and the `Solver` can be detached, suspended and resumed (as when two
  `Solver` share the inner `Block`); `LagBFunction` derives from it
- `Solver::in_event_handler()`, true while `compute()` runs an event
  handler through the new protected `Solver::call_event_handler()`, which
  a `:Solver` uses in place of calling the handler directly

- `cmake/SMSppInstallName.cmake`, installed with the find modules, with
  `smspp_check_install_name()`: on macOS it reads the install name of a
  library with `otool -D` and, when it is neither under `@rpath/` nor the
  path of the library itself, with which a program links but does not
  start ("Library not loaded"), warns with the commands that fix it once
  (`install_name_tool -id`, then `codesign --force --sign -`, as the first
  invalidates the signature); `FindGUROBI` uses it, and so does `FindMOSEK`
  of MILPSolver

- `tools/install_core_deps.sh` (`.ps1`), the installer of the dependencies
  of the core (Boost, Eigen, netCDF-C++4, OpenMP) by the manager of the
  toolchain, as the records of role `core` of `packages.tsv` of the
  umbrella say, which `INSTALL.sh` runs first; the `.ps1` installs nothing,
  vcpkg building those libraries when SMS++ is configured

- the resolver installs the externals that a class needs at build time,
  when the build of its module does not give it, by the installer of the
  module that `packages.tsv` names for the manager of the toolchain of the
  core (`<module>/tools/install_<what>.sh`, at the fallback version of
  `deps.tsv`, in `smspp/externals` of `XDG_DATA_HOME`, never with
  `--system`), then configures with the `<NAME>_ROOT` that it writes and
  builds again; an external that only a package manager installs, or
  whose record has `yes` in the new column `license` of `packages.tsv`
  (Gurobi, MOSEK, CPLEX), is left to the user, and the line says why; the
  option of the module is turned back off also when its build fails

- the resolver does not build where a directory from the real path of the
  tree or of the sources up to the root, or the `CMakeLists.txt` or the
  config of git of the umbrella, of SMS++ or of the modules to build,
  belongs to another than the user and root, or may be written by a group
  that is neither the private group of the user nor one that may write in
  a directory of the `PATH` of root, by `SMSpp_path_owner_untrusted()` of
  `SMSFactoryDir.h`

- the journal of the resolver, `smspp-resolve.journal` next to its lock:
  who builds (host, boot, process and its start time, by the new
  `SMSFactoryProc.h`, with a source per system), the class, the option of
  the module as it was and the group of the command that runs, which
  `SMSppRunner` gives by the new `Options::started`; the next resolution in
  the tree that finds the journal of a process gone, or of one stopped,
  kills that group if it is still there and puts the option back as it
  was; `SMSpp_set_resolve_stop()` sets the function by which the program
  stops a command of the resolver (e.g., at an interrupt of Python), after
  which no other starts in that process, and the resolver waits for the
  lock of the tree only as long as the program does not ask to stop.
  `Runner_test` checks `Options::started`, `ClassMap_test` the list and the
  owner of a path

- `--beside` of `cmake/smspp_module_exports.py`: with `--update`, an
  interface that the `compile_commands.json` does not compile (e.g., of a
  build with Unix Makefiles, or with a compiler that does not build the
  module) takes the flags of a source next to it, so that `--check` of
  `src/SMSpp.cppm` needs only a configuration of SMS++ alone, which builds
  nothing

- The resolver, off by default: with the environment variable
  `SMSpp_RESOLVE` on, `SMSpp_resolve_class()` builds the module of a
  missing class in the build tree of the umbrella (and in the installation
  of `INSTALL.sh`, which it then installs) by `cmake` under `SMSppRunner`,
  its option turned on and back off if the configuration fails, its
  submodule cloned by the configuration, its output in
  `smspp/smspp-resolve.log` of `XDG_STATE_HOME`, one process at a time by
  a lock on a file of the tree, each module at most once per process, and
  the plugin then loaded; it does not build under a channel of packages,
  under MPI, on Windows, or where others may write the tree or the sources,
  and then writes the line with why. `ClassMap_test` checks why it does not
  build

- `SMSppRunner` (`include/details/SMSppRunner.h`), which runs an external
  command with no shell, the arguments as a vector and an explicit
  environment, the standard input from the null device and the two
  outputs merged (or, by `Options::merge_error` false, the standard error
  left as that of the program) and given to the caller as they come, in a
  group of processes of its own (a Job Object on Windows), ended with all its
  processes at a timeout (`SIGTERM`, then `SIGKILL` after a grace) or when
  a function of the caller asks it to stop, and when its leader ends;
  under POSIX by `posix_spawn()`, with no descriptor of the program but the
  standard ones (by `POSIX_SPAWN_CLOEXEC_DEFAULT` on macOS, by
  `posix_spawn_file_actions_addclosefrom_np()` where the C library has it,
  found at run time, else by closing those that are open), and with no
  handler of `SIGCHLD`, as `waitid()` is asked every 10 ms; on Windows by
  `CreateProcessW()`, suspended until it is in the job, which only the
  handles of its streams reach. `search_path()` finds an executable in
  the `PATH`, with the extensions that `path_extensions()` gives (those of
  `PATHEXT` on Windows). `Runner_test` and, under POSIX, `RunnerPosix_test` (also with
  `SMSpp_RUNNER_CLOSE` 1 and 2, the two ways of closing that a recent glibc
  never takes) check it

- the first line of each table of the plugins, `@core` followed by the
  version and the build identifier of the core that has written it, which
  `SMSpp_core_identity()` gives; `SMSpp_load_plugin()` reads a table only
  if it is of the core that runs, as a plugin linked to another build of
  the core may not work with it, or (a DLL, whose name has no version) may
  load that core beside the one that runs, and a class named only in
  tables of another core makes it throw `std::runtime_error`, telling the
  table and its core; a field that either side does not know (`-`) is not
  compared, and a table with no such line is read as before. The build
  identifier, read by `SMSpp_build_id()` of `SMSFactoryId.h`, is the GNU
  build-id of an ELF file, the `LC_UUID` of a Mach-O file or the GUID of
  the CodeView record of a DLL, by one source per format that CMake and
  the makefiles choose, which a change of the run paths keeps (e.g., by
  `cmake --install` or by conda); `PluginFactories_test` checks the line
  and the tables of another version or build

- `RelaxationSolver::get_true_solution_source()`, virtual, and the enum
  `true_solution_source`: whether the true solution of the last
  `compute()` is the solution of the relaxation, a rounding of it or the
  outcome of a heuristic, so that a caller that keeps an incumbent (as
  `BranchAndXSolver` does) can tell what has produced it; by default the
  solution of the relaxation if `has_true_var_solution()`, none otherwise

- `MasterProblemBlockSolution`, the `Solution` of a `MasterProblemBlock`,
  which `MasterProblemBlock::get_Solution()` now returns: the primal and/or
  the dual solution of the master itself, of the hard components and of the
  easy ones, all or some, the latter with the `Solution` for any `Block` or
  with one chosen by a `Configuration` of their own; it can also write one
  component at a time (`MasterProblemBlockSolution_unit_test`)

- `MasterProblemBlock::get_objective_shift()`, the constant between the
  `Objective` of the primal form and the value of the stabilized model, for
  whoever sets the cutoffs of its `Solver`; `needs_dual_solution()`, whether
  the results of the master need the dual solution; and `set_reference()`
  with the parameter t as well, which writes once what depends on both the
  stability centre and t (`MasterProblemBlock_unit_test`)

- `MasterProblemBlock::get_model_values()`, the value at a point of the model
  of each component, that of its rows and of its lower bound, and the total
  one, as opposed to those of `get_FiBLambda()`, which are what the solution
  of the master says that they are; `MasterProblemModelValueSolver`, the
  trait of a `Solver` of the master that has them at its solution

- `MasterProblemBlock::Sensitivity`, the solution of the master as a function
  of t (the multipliers, d, the value of the model, the optimal value) with
  the interval of t where it is exact and the bounds that hold elsewhere, and
  `MasterProblemSensitivitySolver`, the trait of a `Solver` of the master
  that can compute it

- `Solver::lend_id()` lends an identity to (or, with `nullptr`, takes it
  back from) each `Solver` of a range, as an entity that has had one lent
  does with the `Solver` it drives on a `Block` it may own with it;
  `LagBFunction::set_id()` and `BendersBFunction::set_id()` use it for the
  `Solver` of their inner `Block`; `Solver::LentId` lends an identity to
  one entity or to a range of them (or to each given to its `add()`) for as
  long as it lives, and gives each back the one it had at its end (also
  when an exception leaves) or at `give_back()`, as
  `LagBFunction::compute_Lipschitz_constant()` does with its `BoxSolver`,
  which before kept the identity lent when an exception left;
  `test/tests_BlockLock.cpp` checks it

- the target `<module>_all`, which the first `smspp_keep_module()` of a
  module defines [see `cmake/SMSppModule.cmake`]: it builds every library
  and program of the module but those of its `test/` directory, i.e., what
  its install rules install, so that `cmake --build <build> --target
  <module>_all` followed by `cmake --install <build>/<module>` installs the
  whole module, as whoever adds a module to an installed core needs

- `smspp-pins.tsv`, installed in `<libdir>/smspp` next to the map of the
  classes and copied next to it in the build tree: the path, the URL of the
  repository and the commit pinned of each submodule of the umbrella that
  built the core, written by `cmake/SMSppPins.cmake` out of the gitlinks
  when the umbrella is a checkout of git, and copied otherwise from the one
  that `packaging/tarball.sh` of the umbrella puts at the root of a tarball;
  a core built out of the umbrella has none

- `NcLock`, in `SMSnetCDF.h`: a scope in which this thread alone calls the
  netCDF library, by one recursive mutex of the whole program, to be held
  by any code that reads or writes netCDF where other threads may do the
  same

- `BendersBFunction::set_inner_log()` and `get_inner_log()`: the log
  stream of the `Solver` of the inner `Block`, given to the current one and
  to each new one by the first `compute()` that uses it, as in
  `LagBFunction`; a caller that gives the log to the `Solver` of the inner
  `Block` before then could not reach it (`BendersBFunction_unit_test`)

- `LagBFunction::set_inner_log()` and `get_inner_log()`: the log stream
  of the inner `Solver`, given to the current one, if no `BlockSolverConfig`
  of `set_lazy_inner_BlockSolverConfig()` is still to be applied, and to
  each new one by the first `compute()` that uses it, as the one that such
  a `BlockSolverConfig` registers; a caller that gives the log to the
  `Solver` of the inner `Block` before then could not reach it

- `FakeSolver::scoped_lock_Modification_list()`, which returns a
  `FlagLock` on the list of the `Modification`, given back however its
  scope is left, also by an exception, in place of the pair
  `lock_Modification_list()` / `unlock_Modification_list()`, which stays

- `Solver::mod_back()` and `Solver::mods_after()`, protected: the first
  marks the back of the queue of the `Modification`, the second gives, in
  one step under the active lock of the queue, those that came after the
  mark, all of them when an `NBModification` has cleared the queue since

- `FilenamePrefix`, in `SMSTypedefs.h`: a prefix of file names that any
  thread sets and reads, the reference that `get()` returns staying valid
  and unchanged after a later `set()`

- `FlagLock`, a scoped active lock on a `std::atomic_flag`, which clears it
  by `unlock()` or however the scope is left, also by an exception

- `BlockLock`, in `Block.h`: a scoped lock of a `Block` that takes the
  `lock()` (or the `read_lock()`) on behalf of an owner unless the owner
  already owns the `Block`, as the comments to `Block::is_owned_by()`
  advise, and gives it back exactly once, by `unlock()` or by its
  destructor, hence also when an exception leaves the stretch; `operator
  bool()` tells if the `Block` can be used, `owns_lock()` if the lock has
  to be given back; `tests_AbstractBlock` checks it

- `MasterProblemBlock::get_vertical_count( k )`, the number of vertical
  rows in the bundle of the k-th hard component, the twin of
  `get_diagonal_count( k )`; `get_vertical_count()` is their sum, and the
  tester of `tests/SMS++/MasterProblemBlock` checks both against its data

- `C05SumFunction::set_equal_shares()`, which shares out an absolute
  accuracy asked of the group (`dblAbsAcc`, `dblAAccLin`, `dblAAccMlt`) in
  equal parts among its members instead of in proportion to what each of
  them was worth at its last evaluation, the default; a setter and not a
  parameter, since every int parameter of the group goes to the members;
  `tests_C05SumFunction` checks both shares

- `SMSpp_resolve_class()`, which `Block::new_Block()` and
  `Solver::new_Solver()` call with a class that no plugin has, before they
  throw as before: if the map of the classes of the modules has it, a line
  on `std::cerr` says which module (or which target of a built module) has
  it, the external libraries it needs, and how to get it where the core
  runs: the commands of CMake with `-DBUILD_<module>=ON` in the build
  tree, the same with `cmake --install`, both with the `--config` of the
  build of the core, or `INSTALL.sh` (`INSTALL.ps1`) without the
  `--without-<name>` of the library it needs, in the installation of
  INSTALL.sh, the package of the module in the channel named by the option
  `SMSpp_CHANNEL` of the build or by the environment variable of the same
  name (e.g., `sudo apt install libsmspp-<acronym>`), the umbrella for the
  package of conda (a record of `conda-meta` that lists the library, not
  any core in an environment of conda) and for a channel with no package
  of it, the library to link with a static core; an external that the
  class needs at run time only (`<name>:run` in the map, with the option
  of CMake that makes it so, if any, e.g.,
  `gurobi:run=MILPSolver_GUROBI_RUNTIME` of `GRBMILPSolver`, which opens
  Gurobi when it is used, or
  `flatzinc:run` of `FlatZincCSPSolver`, which runs the bundle of MiniZinc)
  is said to be needed at run time, and is not among the `--without-<name>`
  of `INSTALL.sh`; once per class, and nothing for a class that the map has
  not, nor for a record whose module, target, acronym or lists have
  characters other than letters, digits and `_+-` (and the `:run` of an
  external), nor from `Solver::has_Solver()`; `PluginBuildDir_test` checks
  the channel of conda

- `lib/smspp-classes.tsv`, the map of the classes of the modules (module,
  target, acronym of the packages, modules needed, external libraries,
  those needed at run time only as `<name>:run` or `<name>:run=<option>`,
  access), written out of
  the sources of the modules by `packaging/gen_class_map.py` of the
  umbrella, which the workflow `Class map` of the umbrella brings up to
  date when a module adds or removes a class, copied by CMake in the
  subdirectory `smspp` of the directory of the plugins of the build tree,
  by the makefiles in `obj/smspp`, and installed in `<libdir>/smspp`, the
  subdirectory `smspp` of the directories of the tables, where
  `SMSpp_resolve_class()` looks for it; with the makefiles in an umbrella,
  the line says to get the module by `git submodule update --init
  --recursive`, since a module may have submodules of its own;
  `ClassMap_test` checks the line of each case

- `lib/channels.tsv`, the channels of the core and what gets a module in
  each (`static`, `tree`, `install`, `make`, `conda`, `apt`, `aur`,
  `vcpkg`, `spack`, a core of no channel, any other channel, a module with
  no package, and the address of the umbrella), a copy of the table of the
  umbrella that `packaging/gen_class_map.py` writes and checks, copied and
  installed with the map, from which `SMSpp_resolve_class()` takes the
  line it writes, so that a new channel is a new record and no change of
  the code; `ClassMap_test` checks the lines of the channels as before and
  that of a channel that only its copy of the table has

- `lib/deps.tsv`, `lib/packages.tsv` and `lib/toolchains.tsv`, copies of
  the tables of the umbrella that `packaging/gen_class_map.py` writes and
  checks with the map, installed with it in `<libdir>/smspp`, where their
  generic names collide with nothing, for the installers of the modules,
  which otherwise download them from the umbrella

- `Block::get_Solver_version()`, a number that grows each time a `Solver`
  is registered, unregistered or replaced in the `Block`, so that one who
  keeps a pointer to a registered `Solver` can tell a new one allocated at
  the address of a deleted one

- `SMSpp_dir_open_to_others()` and `SMSpp_dir_closing_command()` in
  `SMSFactoryDir.h`, by which the loader of the plugins tells whether
  others may write in a directory of the tables, and which command closes
  it: by the permissions of POSIX (`SMSFactoryDir-posix.cpp`), or by the
  owner and the access list of Windows (`SMSFactoryDir-windows.cpp`), where
  the others are all but the user, the administrators, the system and
  TrustedInstaller, and an entry counts if it grants them the right to
  write, to append, to delete a child, or to change the list or the owner;
  the build compiles the source of its system; `PluginDirPerms_test`
  checks that a directory of `SMSpp_PLUGIN_PATH` is read while only the
  user may write in it, refused once others may, and read again after the
  command that the error tells, and `PluginBuildDir_test` refuses the
  directory of the plugins of a build tree that others may write in also on
  Windows

- `ThinComputeInterface::set_value_estimate( lo , up )`: the caller tells
  the next `compute()` that the value it computes (the optimal value of the
  `Objective` of the `Block`, for a `Solver`; the value at the current
  point, for a `Function`) is in [ `lo` , `up` ], [ -INF , +INF ] meaning
  nothing known; the estimate serves that `compute()` only, and the object
  uses it (a cutoff that keeps the optimum, a global bound, the level of a
  level method) or ignores it, as the base class does. Only the objects
  that use it keep it, and only the end they use: `Solver` keeps nothing.
  `LagBFunction` gives it at once to its inner `Solver` as ( c - y b ) / W
  and `BendersBFunction` to the `Solver` of its sub-`Block` divided by the
  weight (the two ends exchanged for a negative one), as their cutoffs,
  keeping nothing, and a `compute()` of theirs that does not reach the one
  of the `Solver` takes it back; `LagBFunction_test` and
  `BendersBFunction_test` check that it serves one `compute()` and reaches
  the inner `Solver` in its units

- the parameters of the `Solver` of the inner `Block` behave as those of
  `BendersBFunction`, as in `LagBFunction` and `InvestmentFunction`:
  `intMaxThread`, `intEverykIt` and `dblEveryTTm` (those of
  `ThinComputeInterface`) are given to it by their name, and those of the
  `:Solver` itself are reached by name and by an index past
  `intLastBendersBFPar` (`dblLastBendersBFPar`, and past the last of
  `C05Function` for the other types), with `set_par()` and `get_*_par()`
  of all the six types

- `FunctionMod::shift_of( mod , maximum )`, the shift of the optimal value
  of a problem changed by `mod`, as its bits of region and objective say
  (+INF, -INF or NaN), which `LagBFunction` used on its own and which the
  Functions whose value is that of an inner Block can now share

- `MasterProblemBlock::get_aggregate_combination( k , comb , eps ,
  all_rows )`, the combination of the rows of the k-th hard component that
  replaces them in a full bundle: the diagonal rows with their multipliers
  divided by their sum (with `all_rows`, also the vertical ones on the same
  scale), or the vertical rows divided by theirs if the diagonal ones have
  no mass, the lower bound of the component never entering

- `MasterProblemBlock::get_step_scale()`, the parameter t~ of the proximal
  master problem whose step is that of the master: t mu under the proximal
  and doubly stabilized ones, mu the mass of the rows, the multiplier of
  the level row in pure level and t under the trust region, so that d* = -
  t~ z* in both forms and the Delta* of the master is Sigma* + D*_{t~}( z* )

- `MasterProblemBlock::is_lambda_fixed()`, true if the master is in the
  dual form with lambda fixed to 1, as some easy component is not scaled by
  it: then the pure level master is the proximal one with the step scale
  1 + r, which no level makes empty

- `MasterProblemBlock::get_component_mass( k )`, the sum of the
  multipliers of the diagonal rows of the k-th hard component and of its
  lower bound, by which `get_aggregated_subgradient( k )` and
  `get_aggregated_alpha( k )` divide, so that z*[k], the part of the
  component in the stationarity of the master, is a convex combination of
  its rows and of its lower bound also where the errors of the multipliers
  are not small with respect to lambda

- `MasterProblemBlock::set_alpha_refresh( r )`: at every r-th move of the
  reference the constants of the rows are recomputed from the raw constants
  of the cuts, which the master keeps, with a compensated scalar product
  and sum, rather than shifted by the move, whose roundings add up over the
  moves; 0, the default, always shifts them

- `MasterProblemBlock::get_box_multipliers()`, the multipliers of the
  sides of the box [ L , U ] at the optimum of the master, normalized as
  `get_z_vector()`, so that z* plus those of the lower sides minus those of
  the upper ones is the aggregate of the rows of the model: in the dual form
  the box slacks, in the primal one (proximal and trust region) the
  difference between the aggregate of the rows and z*

- `C05SumFunction::set_current_combination()`, which makes the current
  linearization of the group the sum of given diagonal linearizations of
  the members (or of the horizontal ones at their bounds), whatever their
  names, so that a solver can build from the pools of the members the
  largest linearization of the group at a point and store it

- `Solution::follow_sides()`, which tells a `Solution` that a
  Modification has changed only the sides of some Constraint of its
  `Block` and asks it for a copy moved to the point that the same structure
  (for a basic solution of a Linear Program, the basis) gives for the new
  sides; the base class returns nullptr, i.e., the `Solution` does not
  know how its point depends on the sides

- `intPoolSides` of `LagBFunction` (default 0): with 1, a Modification
  that changes only the sides of some Constraint of the inner `Block` moves
  the `Solution` of each entry of the global pool by
  `Solution::follow_sides()`, and an entry so moved and feasible stays in
  the pool with its linearization recomputed (the dual values of the inner
  `Block` being kept, as by `global_pool_to_block()`), instead of being
  deleted if infeasible; the `LagBFunctionMod` of type
  `AllLinearizationChanged` with shift() NaN names the moved entries, and
  that of type `GlobalPoolRemoved` the deleted ones, the two in one
  `GroupModification`; `get_pool_moved()` counts the entries moved since
  the construction, and `get_pool_purged()` those deleted [see Fixed].
  `LagBFunction_unit_test` checks it on a `Block` whose `Solution` follows
  the sides, with `intPoolSides` read from
  `LagBFCfg-sides.txt`, `Modification_test` that the base class moves
  nothing, and `Misc_unit_test` the parameter by index and by name

- `SMSpp_load_library()` and `SMSpp_library_symbol()` of `SMSFactory.h`,
  by which a class that wraps an external library opens it when it is
  used instead of linking it, so that the class is built and runs where
  the library is not there: the names of the library are tried in the
  directories given and then where the system looks for libraries, with
  the decorations of the system, and the library stays loaded until the
  end

- `SMSpp_set_usable()` and `SMSpp_is_usable()` of `SMSFactory.h`, by which
  a class that opens an external library when it is used tells the
  factories how to know whether the library is there, and
  `Solver::has_Solver()` answers false for a `:Solver` whose library is
  not there, so that who picks the first `:Solver` of a configuration that
  can be used (e.g., `MMCFMaxMinSolver`, and the tests) passes over it

- `Misc_unit_test` checks that each class of the core that redefines some
  `set_par()` or `get_*_par()` has all of them, by index and by name, and
  that a double reaches the version of the double

- `LagBFunction::apply_lazy_inner_BlockSolverConfig()`, which applies the
  `BlockSolverConfig` of `set_lazy_inner_BlockSolverConfig()` before the
  first `compute()`: whoever owns the inner `Block` during `compute()` needs
  it, since a `Solver` registered then may fail to lock the inner `Block`;
  `LagBFunction_unit_test` checks it

- the supports of the hard components of `MasterProblemBlock`: given to
  `configure()`, in any order, they keep each cut of a component on the
  Variable that the component depends on rather than on all of them, which
  `get_hard_support()` and `has_hard_supports()` return; a dense cut given
  to `add_cut()` is gathered on the support, out of which it must be 0, and
  `add_vars()` takes the new Variable of the support of each component;
  `PolyhedralFunctionBlock::set_conjugate_constraint()` takes the coupling
  rows of the Variable of the dual master, which `set_coupling_rows()`
  changes

- `MasterProblemBlock::remove_from_support()` and
  `MasterProblemBlock::add_to_support()`: a hard component loses some
  Variable that stay in the master, or gets some that are there already,
  with the coefficients of its cuts on them; the rows of the component are
  changed in place, with the same raw constants, by the Modification of
  their coefficients and constants only, so that the Solver of the master
  keeps them; `PolyhedralFunctionBlock::remove_coupling_terms()` takes
  the terms of a component out of the coupling rows of the dual master that
  stay there

- `LagBFunction::computed_at_current_point()`, true if the last `compute()`
  was done at the current values of the active Variable, i.e., if what the
  inner Solver holds (e.g., its dual solution) belongs to the current
  point

- `SMSppSOplugin` of `lib/makefile-shared`, by which the makefile of a
  module declares a class wrapping an optional external library: where the
  objects of the module go in its shared library, the class goes in a
  plugin of its own, `D/obj/lib<name>.so`, made by the rule of that library
  together with its table, which the tool `smspp_plugin_names` (made by the
  makefiles too) writes in `obj/` of the core, next to `libSMS++`, and its
  libraries are taken out of those of the module, as with CMake; a program
  that links the objects of the module as they are (by its `makefile-s`)
  links the class and its libraries as before. `SMSppSOlib` leaves as they
  are the objects that are in no `obj/` of a module (e.g., those of a
  program), so that a program calls it on its own objects, and takes the
  object of a module reached by two paths once

- `smspp_backend( <module> <name> <var> )` of `SMSppModule.cmake`, which
  gives the target of a class wrapping an optional external library: with
  the shared libraries the plugin `<name>`, linked to the library of the
  module and taking its version, so that neither the module nor whoever
  links it needs the external library, and with the static ones the
  library of the module; and `smspp_link_modules( <target> <name> ... )`,
  which links `<target>` to the library of each module named that is there
  and is static, those that are shared being loaded as plugins when the
  factory is asked for one of their classes

- `SMSppSOload` of `lib/makefile-shared`, the counterpart of
  `smspp_link_modules()` for the makefiles: after `SMSppSOlib`, a program
  links only the library of the core and those of the modules whose classes
  it names, the other libraries of the modules, which the makefiles make
  with their tables `D.smspp` next to `libSMS++` as CMake does, being
  loaded by the factory when it is asked for one of their classes
- the argument `flat` of `AbstractBlock::mirror()`, the indices of the
  inner Block of the mirrored one that are copied into the copy itself,
  with all their inner Block, their Objective summed into the one of the
  copy with the weight of the path; it is what a Solver reading the root
  of a Block and one component per inner Block, as `BundleSolver`, needs
  when some inner Block are part of the root; `mirror_of_Block()` is public
  and gives the copy of any Block of the mirrored tree

- `BendersBFunction::set_pareto()`, a replica of the inner Block whose
  active Variable hold a core point, whose diagonal linearization, the
  Pareto-optimal cut of Papadakos, is given as one more after those of the
  Solver of the inner Block, the core point moving towards the current
  point each time; and the argument `first` of
  `BendersBFunction::set_phase_one()`, by which the cut of the phase one
  comes before the unbounded dual direction of the Solver

- `ConeConstraint`, the Constraint \( F x + g \in K \) with \( K \) a
  closed convex cone, and its four cones of vectors: `SOConeConstraint`,
  `RotatedSOConeConstraint`, `ExponentialConeConstraint` (in the order
  \( ( t , s , r ) \)) and `PowerConeConstraint`, with the
  `ConeConstraintMod` and `ConeConstraintModVars*` that their setters issue,
  the violation of each cone and a cut separating a point out of it [see
  `ConeConstraint.h`]; `SOConeConstraint::quadratic_form()` and
  `RotatedSOConeConstraint::quadratic_form()` give the `QuadFunction` of
  the quadratic row of a cone whose F selects and scales Variable, the
  squared norm of the constant rows of w going to the rhs; the dual of a cone of vectors is a vector kept in
  `VectorConeConstraint`, empty for zero. The groups of cones are read and
  written by `RowConstraintSolution` (k values per cone, and the kind and
  the offsets of each group, serialized only if some group is of cones),
  found by the inspection, printed and checked by `AbstractBlock` (whose
  `is_feasible()` checks a direction \( d \) as \( F d \in K \)), given a
  zero dual by `BoxSolver`, and left empty by the `mirror()` of
  `AbstractBlock`, which records the issue; `write_lp()`, `write_mps()`,
  `write_is()` and `serialize()` of `AbstractBlock` refuse a group of cones
  that is not empty, and `get_R3_Block()`, `reduced_cost()` and the
  constant of the cut of `BendersBFunction` a cone that is not relaxed,
  naming the cone.

- `BaseGroup::get_cell_size()`, the number of elements a cell holds, which
  tells the cell and the position of each element that `for_each()`
  reaches also for a class derived from the type of the group; `print()`
  of `AbstractBlock` uses it to name the cones of a dynamic or jagged group
  of such a class

- support for affine dependence of the constant terms of a
  `PolyhedralFunction` on parameter Variable, with explicit updates
  via `update_from_parameters()`. The dependence is preserved by
  serialization and R3 copies of `PolyhedralFunctionBlock`. Parallel
  and redundant rows can be removed treating the parameter Variable
  as either fixed or free.

- `BranchingRule`, the choice of the variable to branch upon and the
  estimates of the children that a `RelaxationSolver` branching upon
  fractional variables delegates to it: the strategies `eMostFractional`,
  `eStrongBranching` (the product score on the first candidates, a child
  not evaluated counting as no improvement) and `eLearned` (a model read
  from a file), the log of strong branching, the pseudocosts learned from
  strong branching and from the bounds the `RelaxationSolver` observes, and
  the estimates of `PseudoCosts` with the priors of `LearnedPseudoCosts`;
  the `RelaxationSolver` keeps which variables are candidates, how a child
  is evaluated and the `Change` of the children [see `BranchingRule.h`].

- the differential override `*file.txt +` of the text format also for a
  `BlockConfig`, whose body is the number of the slots that change followed
  by, for each of them, its name (that of its group in netCDF) and its
  `Configuration`, which replaces that of the file, the other slots and the
  differential flag being kept; hence, a `BlockConfig` that differs from
  another one in a slot is written as the other one followed by that slot
  alone; a negative or unreadable number of slots, more slots announced
  than given, an unknown slot and a slot without its `Configuration` are
  refused [see `BlockConfig::merge_overrides()`].

- the differential override `*file.txt +` of the text format also for a
  "meta"-configuration, `SimpleConfiguration< std::map< std::string ,
  Configuration * > >`: each entry of the body replaces the one of the same
  key or is added, the others being kept, so that a meta-configuration that
  differs from another in some classes is written as the other one followed
  by those classes alone; a negative number of entries and an entry without
  its `Configuration` are refused.

- `reduced_cost()`, which reconstructs the reduced cost of a `ColVariable`
  out of the dual values stored in the `RowConstraint` where it is active,
  i.e., the derivative of the Lagrangian function with respect to it, with
  the `Objective` found among its active stuff (weighted as from the root,
  or from a given `Block`) or given, with or without the dual values of its
  `OneVarConstraint`, the latter giving the part of the reduced cost left
  to the bounds implied by its type, for which the `ColVariable` has no
  dual value [see `ColVariable.h`].

- `NcDeferredPuts`, a scope in which the `serialize()` of `SMSnetCDF.h`
  define their netCDF variable at once and write its data at the `flush()`
  of the scope, all of it in a single data mode: in a netCDF-4 file every
  passage from define mode to data mode writes the metadata of the whole
  file and flushes all its variables, hence writing each variable as it is
  defined costs quadratic time in the number of variables, which the
  deferred writing makes linear; scopes nest, each one writing the data
  deferred since it began [see `SMSnetCDF.h`].

- `dblAZeroAbs` and `dblAZeroRel` of `BendersBFunction`, an
  absolute threshold and one relative to the largest entry (in absolute
  value) of the row, under which (or at which) an entry of the matrix A of
  the mapping is set to 0 when it enters A and when either is set, the rows
  that change issuing the `BendersBFunctionMod` of `modify_rows()`; both are
  0 by default, which takes A as it is given
  [see `BendersBFunction::dbl_par_type_BendersBF`].

- `SMSpp_load_plugin()`, by which `Solver::new_Solver()`,
  `Solver::has_Solver()` and `Block::new_Block()` load the shared library
  that registers a class that the program is not linked to, a plugin, and
  keep it loaded; which plugin registers which class is told by the table
  of the plugin, the `.smspp` file next to it [see `SMSFactory.h`]; the
  libraries that a plugin links are looked for also in its directory, where
  a DLL finds those copied next to it.
- `smspp_plugin()` in `SMSppModule.cmake`, which makes a shared library a
  plugin, with its table written by the tool `smspp_plugin_names` of the
  core, and `Solver::get_factory_names()` and `Block::get_factory_names()`,
  the names of the classes in the factories; the shared library of every
  module is a plugin as well, its table written by `smspp_keep_module()`,
  so that a program linked to the core alone builds any `:Block` and any
  `:Solver` of the modules that are built or installed; a plugin goes in
  `SMSpp_PLUGIN_DIR` itself also with a generator of several configurations
  (e.g., Visual Studio), which would put it in a sub-directory named after
  the configuration, where the loader does not look.

- `MasterProblemBlock::set_fixed_curvature()`, by which the dual master
  problem of the proximal stabilization has z' = sqrt(t) z in place of z:
  its quadratic term no longer changes with t, which is in the coefficients
  of z' in the coupling rows instead, so that a Solver that drops its basis
  when the quadratic term changes (as GUROBI does) re-optimizes from it
  after a change of t; the problem and what is read from it are the same

- `lib/makefile-shared`, by which the makefiles put the objects of each module
  in a shared library by default, as CMake does, linked against those of the
  modules it depends on and found by its run-time path (a DLL on Windows,
  which exports all its symbols, is kept by its `SMSpp_force_load_` function
  and found on the `PATH`), and the objects as before with `SMSppSTATIC`; the
  objects are compiled by `-fPIC` but on Windows, and `makefile-lib` still
  archives `libSMS++.a`

- `BendersBFunction::set_global_lower_bound()`, which gives the value
  that `get_global_lower_bound()` returns, e.g., 0 for a sub-Block whose
  Objective is a sum of squares, so that a bundle method keeps its
  cutting-plane master bounded

- `BendersBFunction::set_phase_one()`, which gives a phase one whose
  linearization is the vertical one when the sub-Block is infeasible and
  its Solver gives no unbounded dual direction, as a Solver of convex QPs
  usually does not

- `memo_cast()` and `memo_pointer_cast()` in `SMSTypedefs.h`, which give
  what `dynamic_cast` and `std::dynamic_pointer_cast` give with the cast
  made only once for each dynamic type, for a hierarchy with no virtual
  base

- `cmake/SMSppModule.cmake`, installed and included by the package
  configuration file, with the functions by which the modules build the same
  way on every system: `smspp_keep_module()`, `smspp_keep_modules()`,
  `smspp_copy_runtime()`, `smspp_install_rpath()`, and `SMSpp_BASH` and
  `SMSpp_CMAKE_DIR`; a build with static libraries needs CMake 3.30, which
  links each archive whole once

- `cmake/FindCPLEX.cmake` and `cmake/FindGUROBI.cmake`, the find modules of
  all the modules, which look for every layout of the libraries and import a
  DLL where they find one, with no test on the system or on the architecture

- the parameter `intPoolQuadMem` of `LagBFunction`, which chooses what
  happens to the convexified linearizations of the global pool when the
  quadratic coefficients of the `DQuadFunction` in the Objective of the
  inner Block change: 0 (the default) deletes them, 1 keeps in each
  linearization the convex combination of the squares of the values of
  its Variable and updates them exactly

- `DQuadFunctionModVarsRngd` and `DQuadFunctionModVarsSbst`, which
  `DQuadFunction` issues when Variable are removed, carrying the changes of
  their linear coefficients (as those of `LinearFunction`) and of their
  quadratic ones

- `R3BSolver`, a Solver that solves the Block it is attached to through one
  of its R3 Block, configured from file only: the extra Configuration of its
  ComputeConfig gives the Configuration that makes the R3 Block, its
  BlockConfig and the BlockSolverConfig of its Solver; the Modification of
  the Block are mapped to the R3 Block as they come, the solution is mapped
  back, and `intR3BKind` says which bounds of the R3 Block are bounds of the
  Block (both for a Reformulation, the dual one for a Relaxation, the primal
  one for a Restriction)

- the LP dual of an `AbstractBlock` as one of its R3 Block, asked to
  `AbstractBlock::get_R3_Block()` by a `SimpleConfiguration< int >` of value
  `AbstractBlock::kDualR3B`: the dual of the problem of the whole subtree,
  with the weights of its Objective and Variable, as an `AbstractBlock` with
  one dual Variable per finite side of each row (a free one for an equality)
  and one row per column, the bounds of the ColVariable and their fixing
  being rows as well, and a Variable outside of the subtree being a
  constant, with the value it has when the dual is made;
  `map_back_solution()` writes the dual values of the RowConstraint and the
  values of the ColVariable that the solution of the dual gives (the dual
  values of the bounds of the ColVariable, which have no Constraint, are
  lost), `map_forward_solution()` the reverse, `map_forward_Modification()`
  maps the changes of the costs and of the constants of (P) to the sides
  and the constant of the dual, and those of the sides of (P) to the costs
  of the dual unless a dual Variable should appear or go, returning false
  for any other change, after which the dual has to be made again; anything
  that is not a Linear Program throws `std::logic_error`; since a mirror is
  an `AbstractBlock`, this is the dual of the abstract representation of
  any Block

- `R3BSolver::intR3BDualSol`, by which `get_var_solution()` has the inner
  Solver, if it is a CDASolver, write its dual solution in the R3 Block as
  well before the solution is mapped back, as the LP dual of an
  `AbstractBlock` needs, the values of the ColVariable being minus the dual
  values of the rows of the dual; 0 by default, which writes the primal
  solution alone

- `BoundCertificate` and the optional methods
  `RelaxationSolver::get_bound_certificate()`, `prepare_bound_shift()` and
  `shifted_bound()`, by which a RelaxationSolver bounds a node of an
  enumeration tree again after a change of the data without solving it,
  from the bound of the node over its box (a change of the Objective) or
  from the multipliers kept with the node (any change of the data); the
  defaults say that it cannot, and the driver then solves the node

- `intNoGood` of `BendersBFunction` (default 2), by which the
  linearizations are the no-good cuts on the active Variable that appear in
  the mapping, valid when these are binary: the vertical one forbids the
  current point alone (the weakest combinatorial Benders cut of Codato and
  Fischetti), the diagonal one is the optimality cut of the integer
  L-shaped method of Laporte and Louveaux, written with the global lower
  bound of the function. Bit 0 makes the vertical linearization the no-good
  cut always, bit 1 makes the no-good cuts those of an inner Solver that
  gives no dual information (one that is not a `CDASolver`, or a
  `:MILPSolver` of a mixed-integer inner Block), so that a subproblem
  without duals gives its cuts to `BundleSolver` like any other; at a point
  where these Variable are not binary `std::logic_error` is thrown, the cuts
  being valid there only. They are stored in the global pool with their
  coefficients and constant, there being no dual solution to compute them
  out of, are serialized as `BendersBFunction_Coef_X` over the dimension
  `BendersBFunction_NumCoef`, and are deleted whenever the function changes

- the interval of the change of a `FunctionMod`: `set_shift_interval()`
  says that the change of the value lies in [ lo , hi ] at every point,
  `shift()` keeping what it says, and `shift_lower()` / `shift_upper()`
  combine the interval with `shift()`; `LagBFunction` gives it, with
  `shift()` NaN as before, when the linear costs of its inner Objective
  change, from the box of the Variable of the inner Block (the change
  being w sum_j d_j x_j, w the weight of the Objective), `C05SumFunction`
  passes it on and adds it up, `FRealObjective` and `FRowConstraint` read
  the directions of the change from it; `BoxSolver::get_box()` gives the
  box of a ColVariable in a Block
- `Modification::eVariableOp`, a bit of what a `Solver` reads
  [see `Solver::concerned_by()`] that is never in what a `Modification`
  changes: a `VariableGroupMod` says that a `Variable`, or a set of them,
  has just been added or removed, and holds all the `Modification` of the
  changes this causes in the model (linear, quadratic, conic or other
  `Constraint`, and the `Objective`); a `Solver` declaring the bit takes it
  whole, i.e., for removed `Variable` it is enough to be told that the
  columns are gone. It implies `eModVarSet`.
  `Block::variable_ops_taken_whole()` (redefined by `MasterProblemBlock` as
  `concerned()`) tells whether all those who read the removal of `Variable`
  among the `Block`, its `Solver` and those listening to its father declare
  it, and the dual representation of `PolyhedralFunctionBlock` then deletes
  its rows, i.e., its columns, without the removal of the coefficients from
  each row and from the `Objective`, a `Solver` that does not declare the
  bit getting them all as before; the deletion of a subset of rows is
  issued inside a `VariableGroupMod`, as that of a range already was

### Changed

- `LagBFunction` uses as inner `Solver` only the one it registers itself
  [see `C05FunctionBlock`], never a `Solver` that someone else has
  registered to the inner `Block`: the `BlockSolverConfig` of its
  `ComputeConfig` is registered at the first `compute()`, no longer by
  `set_ComputeConfig()`, `intInnrSlvr` is the index among the `Solver` of
  that `BlockSolverConfig`, negative values (-1 included) are refused and
  one too large throws at the attach, `compute()` with neither a
  `BlockSolverConfig` nor a `Solver` throws `std::logic_error`, and the
  parameters of the inner `Solver` read through the `LagBFunction` are
  those of the `Solver` once attached; a test or a tool that registered
  the inner `Solver` by hand gives it to `set_inner_Solver()` instead
- a method that gives information on a solution or on its value (the primal
  ones of `Solver`, the dual ones of `CDASolver`, the linearizations of
  `C05Function`), called inside `compute()` by an event handler, gives that
  of the current iteration, if it has it, and otherwise says that there is
  none (false, or the infinite value of the sense); the rule is in the
  comments to `set_event_handler()` of `ThinComputeInterface`, those of
  `eEverykIteration` and `eEveryTTime` and of the getters point to it, and
  the bounds (`get_lb()`, `get_ub()`) are not concerned. Accordingly,
  `Solver::has_var_solution()` and `CDASolver::has_dual_solution()` of the
  base classes return false, and `Solver::get_var_value()` the infinite
  value of the sense rather than `get_ub()` or `get_lb()`, while
  `in_event_handler()` is true; outside the event handlers nothing changes

- only who changes the registered `Solver`s takes their lock alone, so that
  threads changing sub-`Block`s queue only to pass them a `Modification`

- `MasterProblemBlock::get_aggregated_alpha()` of the dual form with the
  proximal stabilization sums the errors of the rows, as with the other ones,
  rather than reading the total out of the value that the `Solver` gives to
  the `Objective`, hence it is that of the solution that is in the `Block`,
  also after another one is written there; with an empty bundle it is then
  the error of the fictitious lower bounds
  (`MasterProblemBlockSolution_unit_test`)

- `lib/channels.tsv` has the rows of Homebrew (`brew`), MSYS2, Conan, Nix
  and xmake, which were given the line of a channel with no row, and the
  row `install+externals`, which `SMSpp_resolve_class()` takes instead of
  that of its channel for a target that needs external libraries at build
  time, with `{without}`, the options of the installer that leave them
  out: the line of the installation of `INSTALL.sh` for such a target,
  which was written by the code, is now data as the others;
  `ClassMap_test` checks it and the new rows

- `MasterProblemBlock::sensitivity_analysis()` fills a `Sensitivity`, or the
  parts of it that are asked for and that the solution alone gives, for both
  forms of the master and all the stabilizations. The slope of v* in t is
  now - || d* ||^2 / t^2, with which the linear function is a lower bound of
  v* for all the larger t: it was half of that in the dual form (under the
  proximal term), and 0 in the primal one

- `set_inner_block()` of `LagBFunction` and `BendersBFunction` gives the
  old inner `Block` it does not delete back with `nullptr` as its father: a
  `LagBFunction` given another inner `Block` with `deleteold == false`
  cleans the old one up as for `nullptr` (Lagrangian term, `Solver` of the
  `BlockSolverConfig`), rather than leaving it all there with the
  `LagBFunction` as father (`LagBFunction_unit_test`,
  `BendersBFunction_unit_test`)

- the `Objective` of the primal form of `MasterProblemBlock` is updated by
  each method that changes it (`set_t()`, `set_x_bar()`,
  `set_linear_part()`, ...), as that of the dual form is, rather than at the
  next `solve_master()`: before, calling `compute()` of the `Solver`
  directly after one of these solved the old problem
  (`MasterProblemBlock_unit_test`)

- `MasterProblemBlock::concerned()` asks the fathers of the easy inner
  `Block` only until all the kinds of `Modification` are read, since what
  the other ones read then changes nothing of which `Modification` are
  issued [see `Modification::is_of_concern()`]: each father walks up its
  tree, taking the mutex of the `Solver` of each `Block` on the way, and
  `concerned()` is called for each `Modification` of the master problem

- the parameters of `BendersBFunction` for the `Solver` of its inner `Block`
  are kept in a differential `ComputeConfig` that `compute()` gives to the
  `Solver`, whole to a new one and only what has changed to the same one,
  as in `LagBFunction` and `InvestmentFunction`, and in
  `set_ComputeConfig()` they are set after the `BlockConfig` and the
  `BlockSolverConfig` of the extra Configuration; a reset of the parameters
  forgets them, leaving the `Solver` with those of its `BlockSolverConfig`

- `BendersBFunction::compute()` asks a `CDASolver` of the inner `Block` for
  its dual solution (or its dual direction, at an infeasible point) right
  after solving, in the thread that solved, with NaN written before in all
  the dual values of the inner `Block`

- a changed constant of an `Objective` of the inner `Block` makes
  `BendersBFunction` issue the exact shift, moving by it the constants of
  the diagonal linearizations of the global pool, which it keeps; it
  issued the NaN shift and emptied the pool. The shift of
  `FunctionMod::shift_of()` for any other `Modification`, which would keep
  the pool when it is +INF (convex), is written but switched off
  (`c_INF_shift_keeps_pool`), until the meaning of a non-finite shift for
  `BundleSolver` is settled: those still give the NaN shift

- `SMSpp_load_plugin()` throws `std::runtime_error` if the class is
  named only by tables that are not read since others may write in their
  directory (or, for the directory of the plugins of the build tree, in one
  above it), telling the directory and the command that closes it, where it
  returned false and the factory said that the class was not there

- `LagBFunction::restore_purged_solutions()`, and with it the eUnfixX of
  `LagrangianDualRelaxationSolver` with `intApplyStrategy` `eSubproblem`,
  no longer gives back the purged entries as they were, since between the
  fixing and the unfixing the inner `Block` may have changed (a cost, the
  weight of an `Objective`, its structure, another fixing) and an entry out
  of the global pool follows none of these changes, so that its
  linearization may no longer be valid: an entry that has missed a change
  of the structure is deleted; a point is written in the inner `Block`, and
  deleted if a fixed Variable has another value, and its constant and
  subgradient caches are computed again there; a convexified entry, whose
  constant cannot be computed again, is kept as it is only if no constant
  of the pool has changed since its purge and its point can be written,
  and deleted otherwise; the feasibility is not checked otherwise (say, a
  point that is not integer stays); `gpool_el` has the fields `cost_epoch`
  and `struct_epoch` for this; `LagBFunction_unit_test` checks it

- `lib/makefile-c` includes `extlib/makefile-default-paths-mingw` of the
  umbrella in a shell of MSYS2 (where `MSYSTEM` is set), whose paths are the
  prefix of the environment of MSYS2 and its `/opt`, where `INSTALL.sh` puts
  what the installers of the modules build, in place of
  `makefile-default-paths-win`, whose paths are those of vcpkg

- `MasterProblemBlock::set_reference()` writes the new constants of the
  rows of a component by one `PolyhedralFunction::modify_constants()`,
  instead of one `modify_constant()` per row, and computes no product with
  the move when the stability centre has not moved; `set_x_bar()`,
  `set_box()` and `set_t()` write the coefficients of the slacks of the box
  that change, and `set_x_bar()` the terms of z, by one
  `DQuadFunction::modify_terms()` instead of one `modify_term()` per
  coordinate, and the primal box in one channel; the master problem is the
  same, it reaches the Solver by fewer Modification

- `intPoolSides` of `LagBFunction` comes after `intPoolQuadMem`, so that
  `intLastLagBFPar` moves up by one, and with it the indices of the int
  parameters of the inner `Solver` that `int_par_is()` gives through the
  `LagBFunction`; the names are unchanged, and so is what happens by
  default

- `LagBFunction::is_active()` with more than 16 Lagrangian pairs reads the
  position of a Variable in a hash index that `set_dual_pairs()`,
  `add_dual_pairs()` and the `remove_variable[s]()` keep, rather than
  walking the pairs, so that a batch of k queries over m pairs costs O( k )
  rather than O( k m ); as it only reads, any number of threads can query
  the same `LagBFunction` at once

- The Doxygen of `CDASolver::has_dual_solution()`, of `kStopIter` and of
  `kStopTime` gives the contract of a stop: a CDASolver that has a dual
  solution after kStopIter or kStopTime gives it at the dual point of its
  bound (`get_lb()` for a minimization), as after kOK, and says false
  otherwise, so that the linearization made of the two is valid

- breaking: the weight of the Variable of a `Block` is renamed its
  constraints weight, `set_variable_weight()` and `get_variable_weight()`
  (also with `cblock`) being `set_constraints_weight()` and
  `get_constraints_weight()`, `Solver::handles_variable_weight()` being
  `handles_constraints_weight()`, `BlockWeightMod::eVariable` being
  `eConstraints` and the netCDF attribute `VariableWeight` being
  `ConstraintsWeight`, with no alias for the old names: it is one weight
  that multiplies the term of the `Block` (the part depending on the
  Variable of the `Block` and of its sub-`Block`) in every Constraint
  outside of it that is separable by `Block`, i.e., of the form
  \( \sum_b g_b( x_b ) \), so that k identical copies of the `Block`
  contribute \( k g_b( x_b ) \); for a linear Constraint this is
  multiplying the coefficients of the Variable, as before, and in a
  Constraint that is not separable by `Block` it has no meaning and a
  `Solver` refuses it. `AbstractBlock_test` checks the attribute

- The Doxygen of the accuracy parameters gives their tests in LaTeX: those
  of `Function` (`dblRelAcc`, `dblAbsAcc`, `dblUpCutOff`, `dblLwCutOff`),
  the tolerance `dblAAccMlt` of `C05Function` on the multipliers, the test
  of `dblCostTol` of `LagBFunction` on a change of a Lagrangian cost, and
  the constant \( w \beta - g^\top \bar{x} \) of bit 0 of `intLinComp` of
  `BendersBFunction`, the optimality cut of Benders' decomposition; the
  \( \epsilon \)-subgradient of `dblRAccLin` cites Hiriart-Urruty and
  Lemaréchal (1993), chapter XI.
- The Doxygen of the representation of `PolyhedralFunctionBlock` gives
  the row scaling \( 1 / \sqrt{ M_i } \), \( M_i = \max\{ 1 ,
  \| A_i \|_\infty , | b_i | \} \), with the reason for the square root,
  and the band \( [ 10^{-2} , 10^2 ] \) that triggers a new global scale.
- The Doxygen of `MasterProblemBlock` gives `set_C()`, `set_v2_form()` and
  `set_xref_tol()` in LaTeX, with the identity that makes the master the
  same for any tolerance of the latter, and cites Lemaréchal, Nemirovskii
  and Nesterov (1995) for `kLevel` and Fischetti and Lodi (2003) for the
  local branching constraint.
- The enum entries of `intInnrSlvr`, `intNoSol`, `intChkState`,
  `intPushCostToOwner` and `intPoolExtMem` of `LagBFunction`, of
  `intLinComp` and `intSolverIndex` of `BendersBFunction`, of `intPDSol`
  of `BoxSolver` and of `strLogFileName` of `Solver` say what the
  parameter does and its default; that of `intPoolExtMem` states the
  Jensen gap \( \sum_k \theta_k c( x^k ) \geq c( \bar{x} ) \) that it
  is about.

- `smspp_copy_runtime()` makes a program depend on the new target
  `smspp_plugins`, which builds every plugin that `smspp_plugin()` makes,
  so that building a program alone (`cmake --build --target`) builds the
  back-ends it may load too, which before were left out and made it stop
  with a class not present in the factory

- the `std::logic_error` of `AbstractBlock::is_feasible()`, `is_correct()`
  and `print()` for a Constraint group of no class they take begins with
  the name of the method and lists `ConeConstraint` among the classes
  taken; for a group of a `ConeConstraint` that is none of the cones of
  the core it names the cone

- `RowConstraintSolution::sum()` checks the sizes, the kinds and the
  offsets of the groups and the number of nested Solutions, on the whole
  tree of nested Solutions, before it changes any value, so that on a
  mismatch it throws with this Solution as it was, where it threw part-way
  through the sum

- the default tolerance of `AbstractBlock::is_feasible()` is documented as
  `Block::DefaultFeasTol`, the one that the code uses

- `intMaxThread` of `ThinComputeInterface` follows the convention of the
  solvers of MILP and of OpenMP: 1 means that `compute()` only uses the
  calling thread, k > 1 at most k threads, the calling one included, and 0
  as many as the `:ThinComputeInterface` sees fit, up to all the cores, which
  `ThinComputeInterface::max_thread()` gives; the default of `Solver` and of
  `Function` is 1, where it was 0, which meant only the calling thread

- `BendersBFunction` asks the `Solver` of its inner `Block` for the dual
  solution of the last `compute()` once, and computes the coefficients of
  its diagonal linearization once, rather than in each of
  `get_linearization_coefficients()`, `get_linearization_constant()` and
  `store_linearization()`; they are asked again after a `Solution` of the
  global pool is written in the inner `Block`, a `Modification`, a new dual
  solution or a new `compute()`

- `BendersBFunction::compute()`, when the last linearization asked was a
  diagonal one, fetches the dual solution and computes the diagonal
  linearization, its constant comprised when it comes from the bound, so
  that `get_linearization_coefficients()`, `get_linearization_constant()`
  and `store_linearization()` only copy them: a `ParallelBundleSolver`
  computing its components on many threads gets them in the thread that
  has computed the component, rather than in the one that gathers the
  linearizations of all of them

- `Block::serialize( netCDF::NcFile & , int )` and
  `Solution::serialize( netCDF::NcFile & )`, hence also the ones to a file
  and to the image of a file, write the data after all the variables are
  defined, within an `NcDeferredPuts`, and so do `write_stacked()` and
  `write_via_memory()` for each part: a `MultiStageStochasticBlock` of 21
  `TwoStageStochasticBlock` (some 5000 groups and 23000 variables) was
  written in memory and read back in about 2200 seconds, almost all of them
  spent ending the define mode at every variable, and now is in about 90.

- `PolyhedralFunctionBlock::get_row_multiplier()` reads the constraint or
  the theta of the row through a vector of pointers to them, rebuilt when
  the rows change, rather than walking the list up to the row, so that
  reading all the multipliers is linear in the rows rather than quadratic

- `set_function()` of `FRowConstraint` and of `FRealObjective` walk the
  active `Variable` of the `Function` by index, with no iterator made on the
  heap

- `AbstractBlock::sync_linear()` and the dual representation of
  `PolyhedralFunctionBlock` look many `Variable` up among the active ones of
  a `LinearFunction` by walking these once, rather than by one linear
  `is_active()` each

- `BoxSolver` finds the position of a `Variable` in the `LinearFunction` or
  `DQuadFunction` of an `Objective` by a binary search among its active
  `Variable` sorted once, rather than by a linear `is_active()` for each
  `Variable`

- `MasterProblemBlock::find_identical_cut()` finds the copies of a cut
  among the rows with the same hash, kept in a table updated as the cuts
  change, rather than comparing it with every row, in a hard component with
  at least 32 rows; in a smaller one it still compares them one by one, as
  hashing every new and changed row costs more than the comparisons it saves

- `MasterProblemBlock::remove_cuts()` removes many cuts of a hard component
  with one `delete_rows()` of its `PolyhedralFunction`, hence with one
  Modification rather than one per cut

- `MasterProblemBlock` keeps the owner and the row of each slot, and the
  slot of each row of each hard component, in place of a matrix of the slots
  times the components: its memory is linear in the slots, a slot is
  re-claimed in O(1), and removing a cut renumbers only the rows of its
  component that follow it

- the name under which the `SMSpp_insert_in_factory_cpp_*` macros register a
  class, stripped of the whitespaces and of the enclosing parentheses, is
  computed at compile time [see `SMSFactory.h`].

- `MasterProblemBlock` carries the quadratic 0-th component of
  `set_zeroth_quadratic()` also under the trust region and with no
  stabilization, as ( rho / 2 ) x^2 in the Objective of the master, which is
  then a quadratic program, and with its gradient and its linearization
  error in the aggregate of `get_z_vector()` and `get_aggregated_alpha()`

- `BoxSolver`, `MasterProblemBlock`, `PolyhedralFunctionBlock`,
  `LagBFunction`, `BendersBFunction`, `C05SumFunction`, `FRowConstraint`,
  `FRealObjective`, `AbstractBlock`, `Solution` and `Solver` find the type of
  a `Modification`, of a `Function`, of a `Constraint` and of a `Block` by
  `memo_cast()`

- `C05SumFunction` makes the union of the Variable of its members, and
  takes out those that leave it, in time linear in their number rather
  than quadratic, through the map from each Variable to its position

- whether the C++20 modules can be built is told by a small module and a
  unit that imports it, built at configure time by CMake [see cmake/module-
  check] and with the options of the makefiles by makefile-mod, rather than
  by the name and the version of the compiler and of the generator;
  `SMSpp_BUILD_MODULE` is ON by default wherever they build, MSVC included,
  where it was ON with Clang alone, and OFF with a generator that does not
  build modules (e.g., Unix Makefiles), whose configuration goes on

- `BendersBFunction` asks the Solver of its inner Block for a `CDASolver`
  only for what is about the dual solutions: its `intMaxIter`, `dblMaxTime`,
  `dblRelAcc`, `dblAbsAcc` and cutoffs are set on any Solver, while
  `intLPMaxSz`, `dblRAccLin` and `dblAAccLin` do nothing on a Solver that
  is not a `CDASolver` [see `intNoGood`]

- `LagBFunction` gives the `LagBFunctionMod` of a `Modification` that moves
  the optimal value of the inner Block one way only, as
  `lower_bound_stays_valid()` and `upper_bound_stays_valid()` say, the
  infinite shift that says which way the value changes, as
  `BendersBFunction` does, rather than NaN; the shift is still NaN when the
  direction is not known

- the setters of the sides of `FRowConstraint` and of the `OneVarConstraint`
  say in their `RowConstraintMod` which way the feasible region moves, one
  way only when the sides only get tighter or only looser [see
  `RowConstraintMod::regn_of()`], rather than both: a bound tightened in the
  inner Block of a `LagBFunction` or of a `BendersBFunction` gave shift NaN,
  and `BranchAndXSolver` dropped the bounds of all its nodes and its
  incumbent, where it now takes a bound of a `OneVarConstraint` only
  tightened as a restriction, which keeps the bounds and drops only the
  solutions found in the nodes that the bound may cut

- the tests of the core have the label `SMS++`, as those of a module have
  its name, so that `ctest -L SMS++` (e.g., the pipeline of the umbrella
  started for a commit of the core) runs them with the system tests that
  exercise the core

### Deprecated

- `LagBFunction::set_lazy_inner_BlockSolverConfig()`,
  `apply_lazy_inner_BlockSolverConfig()` and
  `lazy_inner_BlockSolverConfig_pending()`, in favor of
  `set_inner_BlockSolverConfig()`, `attach_inner_Solver()` and
  `has_inner_Solver_source()` with `get_inner_Solver()` of
  `C05FunctionBlock`, which every `BlockSolverConfig` of a `LagBFunction`
  now follows

- `FakeSolver::lock_Modification_list()` and `unlock_Modification_list()`,
  in favor of `scoped_lock_Modification_list()`: the pair stays, and now
  takes and gives back the `FlagLock` of the list of the `Modification`
  in place of a spin by hand on its flag

### Removed

- the methods of `MasterProblemBlock` that acted on its `Solver`, or saved
  its solution, on behalf of whoever drives it, which does so directly:
  `solve_master()` (call `compute()` of the `Solver`, then its
  `get_var_solution()` and, if `needs_dual_solution()`,
  `get_dual_solution()`); `set_improvement_cutoff()` (set `dblLwCutOff` of
  the `Solver`, the value of the function plus `get_objective_shift()`);
  `set_max_time()`, `set_int_feas_tol()`, `forward_log()` and
  `get_master_bound()` (set `dblMaxTime` or `dblIntFeasTol`, call
  `set_log()` or `get_lb()` of the `Solver`); `keep_easy_duals()`,
  `restore_easy_primal()` and `restore_easy_dual()` (use a
  `MasterProblemBlockSolution`); `load_problem()`, which did nothing; the
  private `get_master_objective_value()`, which nothing used any more

- `MasterProblemBlock::solve_master()` no longer prints its multipliers on
  `std::cerr` when the environment variable `BS_PRINT_MULTIPLIERS` is set:
  it was a debugging print that nothing uses

### Fixed

- `NetCDF_test` no longer asks that the same `Block` written twice to an
  image in memory give the same bytes, which failed now and then on
  Windows: netCDF-C (up to 4.10.1 at least) stores in the image the times
  of the root group, to the second, so that two images written in
  different seconds differ there; it asks for an image of the same size
  that gives the same `Block`, and the documentation of `NcMemFile` says
  which bytes may differ

- `MasterProblemBlock::get_model_values()` gives for an easy component the
  value at the point it is given of the solution of the inner `Block` that
  the master has found at d*, a lower estimate of the component in the
  units of the master, where before it gave the value at d* whatever the
  point; `tests_MasterProblemBlockSolution` checks it

- `kEasyUnit` (16) of `MasterProblemBlockSolution`: the primal solution of
  the easy components is saved divided by the mass lambda of the dual
  master, i.e., it is the solution u^k of the inner `Block` in its own
  units, and not the lambda u^k that the `Variable` of an inner `Block`
  sized by lambda hold, and it is written as such into the inner `Block`,
  the copy of it in the master getting lambda u^k again;
  `write_sized()` gives back lambda u^k to the inner `Block` that is in the
  master itself; `tests_MasterProblemBlockSolution` checks both with a
  lambda other than 1

- The constant of a linearization of `BendersBFunction` computed from the
  dual values (that of a feasibility cut always, that of an optimality
  cut with bit 0 of `intLinComp` at 0, and the one computed again out of
  a `Solution` of the global pool) adds the part of the bounds implied by
  the type of each `ColVariable` of the sub-`Block`, or by its being
  fixed: each `ColVariable` with a finite nonzero bound of this kind adds
  d times b, d being the reduced cost that its rows and its
  `OneVarConstraint` leave (`reduced_cost()` with `bounds` true, without
  the `Objective` for a feasibility cut) and b the bound at which d puts
  it. Before, these terms were missing, since no dual value
  is stored for such bounds, and the cut was invalid when the `Solver` of
  the sub-`Block` could not write that reduced cost in a
  `OneVarConstraint`, as a `:MILPSolver` with
  `intThrowReducedCostException` 0 (the default) cannot for a column at a
  bound of its type; `compute_linearization_constant()` takes whether the
  linearization is diagonal. `BendersBFunction_linearization_test` of the
  tests checks it on a sub-`Block` with unitary `ColVariable`.

- On macOS, `FindGUROBI` warns when the library of Gurobi has an install
  name that is neither under `@rpath/` nor its own path, as a Gurobi moved
  by hand from `/Library` has (its library keeps the old path, and
  programs linked with it do not start), with the commands that give it
  its new path [see `smspp_check_install_name()`]

- the module `SMSpp` exports `MasterProblemBlockSolution` as well, which
  `MasterProblemBlock.h` declares

- a clone of a `MasterProblemBlockSolution` reads the easy components with
  the `Configuration` of their inner `Block` that the original uses, where
  before it read them with none: with a copy of the inner `Block` in the
  master and a `Configuration` of the latter asking for more than the
  `what` of `MasterProblemBlock::get_Solution()` (e.g., the dual solution
  with `kEasyPrimal` only), the clone did not bring that part from the copy
  into the inner `Block`, and saved stale values;
  `MasterProblemBlockSolution_unit_test` checks it

- in the primal `MasterProblemBlock` with a quadratic 0-th component [see
  `set_zeroth_quadratic()`], its gradient at the solution and its error at
  the stability centre enter the aggregate and its error with the
  coefficient 1 of the objective rather than with the mass lambda of the
  rows, which is smaller than 1 when the row of the global lower bound takes
  some of it: `get_aggregated_alpha()` gave then a Sigma* that could be too
  small, and the trust region an aggregate that was not the one of the
  multipliers; the value of the model at a point is that of the bound row,
  when it is above the rows, plus the change of the quadratic component,
  which the row does not carry, where before the bound was compared with
  the sum of the two

- the members of a `C05SumFunction` with a `dblMaxTime` have their own back
  when its `compute()` ends, where before they were left with what remained
  of the time of the sum, which stopped them also after the limit of the sum
  had been removed; during the call the smaller of the two holds

- `AbstractBlock::read_mps()` skips the comment lines, which start with
  `*`, wherever a line starts, before every section and among the lines of
  each of them, while it skipped only those before `NAME` and threw
  ("Invalid syntax in MPS file") on any other, as on the one that Gurobi 14
  writes in `BOUNDS`

- with two `BundleSolver` on the same `Block`, whose master problems share
  the inner `Block` of the easy components and only the last of which is
  its father, the first one threw out of `add_easy_coupling()` ("the Block
  are not in the same tree") when a Lagrangian term was added or changed,
  and, with a sized copy of the inner `Block`, did not follow in it the
  changes of the inner `Block`, returning a wrong value: the constraints
  weight is computed up to the `Block` of the component, and
  `forward_to_mirrors()` looks for it all along the fathers

- `BlockSolverConfig::apply()` deletes the `Solver` it has created when
  `Block::register_Solver()` throws out of its `set_Block()`, which leaves
  it registered nowhere and was leaked (e.g., the three
  `LagrangianDualSolver` of the cone test of
  `LagrangianDualSolver_unit_test`), and `Block::register_Solver()` tells
  the sons that nobody listens to them through the `Block` when the
  `Solver` that throws was to be its first one

- `MasterProblemBlock::get_FiBLambda()` with no index takes the global lower
  bound into account in the primal form whatever the sense given to
  `configure()`, which is that of the dual one: with a `Solver` that gives
  the values of the rows alone it returned a value below that bound

- the methods factories delete the functions they hold at the end of the
  program, as they did only for one replaced by another under the same
  name: the adapters that `register_method()` allocates (e.g., the two of
  `BendersBFunction::static_initialization()`) were lost when the static
  maps holding them were destroyed

- `test/tests_BlockLock.cpp` gives its `AbstractBlock` the deleters of its
  containers and deletes its `Objective` after it, neither of which an
  `AbstractBlock` deletes

- `BendersBFunction::compute_linearization_constant_from_bound()` throws
  `std::logic_error` if the bound of the `Solver` of the inner `Block` is not
  finite, as that of a `BendersDecompositionSolver` with a bundle-type master
  may be, where it gave a linearization with an infinite constant

- `smspp_copy_runtime()` puts each DLL in the directory of a target by a
  copy aside and a rename, tried again while another program holds the
  file open: the applocal step of vcpkg of another target in the same
  directory, which reads the DLLs without the lock of the copy, found one
  being written and failed with "permission denied" (MSVC, parallel
  builds)

- the loader of the map of the classes takes in its fields only ASCII
  letters, digits and `_+-`, whatever the locale of the program: it asked
  `std::isalnum()`, which under a single-byte locale (e.g., Latin-1) calls
  letters some bytes beyond 127, so that a field with them went into the
  commands of the line of `SMSpp_resolve_class()`; also the blanks that
  `SMSpp_classname_normalise()` takes away and those after the file of a
  table of the plugins are those of the "C" locale, and the option of an
  external for `INSTALL.ps1` puts in upper case only an ASCII letter (a
  Turkish locale made of 'i' a byte beyond 127); `ClassMap_test` checks a
  record with the byte 0xE9 under a Latin-1 locale, if the system has one

- `~Block()` is defined in `src/Block.cpp`, not in `Block.h`: inline, it
  made each module that destroys a `Block` read the static members of
  `Observer` that `release_channel_name()` touches, which a DLL does not
  export, so that the modules did not link with MSVC

- the auxiliary `AbstractBlock` of the redundancy check of
  `PolyhedralFunctionBlock` is told to delete the container of its free
  `Variable`, which it leaked; the Doxygen of `AbstractBlock` says which
  containers and which `Objective` its destructor deletes, and that the
  others belong to whoever made them

- `~Block()` gives back the name of each channel still open in the `Block`,
  as `close_channel()` does: it deleted their `GroupModification`s but kept
  the names, so that after `Observer::max_channel_name` `Block`s destroyed
  with an open channel `open_channel()` threw; the unit test of the
  `Modification`s of `Block` destroys more such `Block`s than there are
  names

- `PolyhedralFunctionBlock::add_Modification()` passes up a change of the
  weights of the `Block` [see `Block::set_objective_weight()`] in every
  representation: in the "linearized dual" one its `BlockWeightMod` reached
  `guts_of_add_Modification_LR_dual()`, which threw as not supported; the
  unit test changes the weights in the natural, primal and dual
  representations

- `get_pool_purged()` of `LagBFunction`, which `intPoolLog` of
  `LagrangianDualSolver` reads, counts every entry of the global pool that
  the `LagBFunction` deletes because a Modification of the inner `Block`
  makes it invalid: it counted only those deleted by a change of the sides
  alone, and missed those that a change of the weight of an `Objective`
  (`BlockWeightMod`), of the quadratic costs (`intPoolQuadMem` 0), of
  other data, the removal of a Variable or of a Constraint, or `intNoSol`
  delete; the entries deleted are the same (`LagBFunction_unit_test`)

- the line of `SMSpp_resolve_class()` gives the commands of the build tree
  of the umbrella (`-DBUILD_<module>=ON`) only to a core that is the
  subdirectory `SMS++` of the project `SMS++_project`: CMakeLists.txt took
  for the umbrella any project that adds the core, e.g., by `FetchContent`
  or `add_subdirectory`, which has no such option; likewise, the makefiles
  take for the umbrella a directory above the core whose `CMakeLists.txt`
  makes that project, not any one that has submodules (`ClassMap_test`)

- `SMSpp_dir_open_to_others()` on Windows takes as open a directory whose
  access list grants to others the right to delete it, by which one renames
  it and puts another at its path, as it did the rights to write, to delete
  a child and to change the list or the owner (`PluginDirPerms_test`) [see
  Security]

- `Block::read_unlock()` reads the owner of the `Block` once: between two
  reads, another thread that read-unlocks or read-locks the `Block` at the
  same time could turn it from `v_ownersLock()` into `ReadOnlyLock()`, and
  the `Block`, read-locked, looked as if it were not, so that
  `std::logic_error` was thrown, which a `BlockLock` swallows, and the
  read-lock was left in place for good (any later `lock()` then slept
  forever, or failed in the thread that had it); `test/tests_BlockLock.cpp`
  checks that 4 threads read-locking and read-unlocking the `Block` 50000
  times each leave it free

- `BoxSolver::compute()`, which may write the `Variable` of its `Block`,
  `lock()`s the `Block` for the whole call by a `BlockLock`, unless its
  identity owns it already (as lent to it), as `Block.h` asks of a
  `Solver` that writes its `Block`, and returns `kBlockLocked` if it cannot
  be locked; `test/tests_BlockLock.cpp` checks that it waits for a lock of
  another thread, refuses one of another owner of its thread and goes on
  under its lent identity; the `BoxSolver` that
  `LagBFunction::compute_Lipschitz_constant()` attaches to the inner `Block`
  has the identity of the `LagBFunction`, which may own it

- The members of a `C05SumFunction` evaluated together are given an
  `intMaxThread` of 1 each, so that they do not take what each was given
  times the members run at once, and get back the one given to the group
  when they are evaluated one at a time again or the group is destroyed:
  the 1 stayed, and wrote over the `intMaxThread` of every later
  evaluation, while `get_int_par()` returned it in place of the one given
  (`C05SumFunction_test`)

- With `intPushCostToOwner` 0, a finite change of the `Objective` of a
  sub-`Block` of the inner `Block` of a `LagBFunction` whose walk up to the
  inner `Block` reaches no father (a sub-`Block` moved under another
  father) is an unpredictable change, an `AlphaChanged` `LagBFunctionMod`
  with NaN shift, as in `BendersBFunction` and `InvestmentFunction`: it
  was an exact shift by a weight missing the `Block`s above the inner one;
  `LagBFunction_unit_test` checks it

- `LagBFunction::cleanup_inner_objective()` stops ignoring the
  `Modification`s of the inner `Block` also when writing back a cost
  throws, by a guard, and writes with the inner `Block` owned, unless
  another entity of the thread owns it: an exception halfway left it
  ignoring them, and so every change of the inner `Block` was lost until
  the next `compute()`; `LagBFunction_unit_test` checks it

- `BendersBFunction::update_constraints()` puts back the flag that makes
  it ignore the `Modification`s of the sides also when `set_lhs()`,
  `set_rhs()` or `set_both()` throws, by a guard: it was put back by hand
  at the end, so that an exception left the `BendersBFunction` ignoring
  every `Modification` from then on

- `LagBFunction::compute()` writes the Lagrangian costs with the inner
  `Block` locked, and with it all its sub-`Block`s, as the ignoring of the
  `Modification`s that the writing causes requires (`f_play_dumb`): only
  the `Block` being written was locked, so that a `Modification` that
  another thread issued meanwhile on another `Block` of the inner one, say
  a change of an original cost, was ignored, and the `LagBFunction` kept
  the old cost; `LagBFunction_unit_test` checks it

- `LagBFunction::set_inner_block( nullptr )` detaches the inner `Block`
  and leaves the `LagBFunction` with none: with `deleteold == true`, or
  with no inner `Block` at all, it dereferenced the `nullptr`
  (`LagBFunction_unit_test`)

- `set_inner_block()` of `LagBFunction` and `BendersBFunction` given the
  inner `Block` they already have never deletes it: with `deleteold` (or
  `destroy_previous_block`) `== true` they deleted it and then took it in
  again, and used it after its deletion (`LagBFunction_unit_test`,
  `BendersBFunction_unit_test`)

- `AbstractChange::apply()` with `eChgLB` or `eChgUB` writes the first
  `BoxConstraint`, `LBConstraint` or `UBConstraint` of the variable that is
  a bound of it in the `Block` the `Change` is applied to, i.e., not
  relaxed and of that `Block` or of one of its sub-`Block`, as
  `BoxSolver::get_box()` reads them; before, it wrote the first one of any
  `Block` and even if relaxed, so that a branching of a back-end that
  cannot write the bounds of a column in the solver only (e.g.,
  `MOSEKMILPSolver`, `DAQPMILPSolver`) could land in a Constraint that the
  problem ignores, the child being equal to its father
  (`Misc_unit_test`)

- The interval of the change of a `LagBFunction` after a change of a cost
  of the inner `Block` [see `FunctionMod::shift_lower()`] takes the box of
  each variable with its extremes not made integer, by the new parameter
  `integer` of `BoxSolver::get_box()`: an inner `Solver` that solves the
  continuous relaxation (e.g., a `:MILPSolver` with `intRelaxIntVars` 1)
  can give an integer variable a value beyond its box made integer, so
  that the interval did not bound the change, and a `BundleSolver` or a
  `SubGradSolver` could move its linearizations, or its lower bound, by
  too little (`LagBFunction_unit_test`)

- A `Block` deleted with a nested channel still open deletes the outermost
  `GroupModification` of the channel, which owns the nested ones: it
  deleted the innermost one, owned by a `std::shared_ptr` of its father,
  and leaked the rest of the tree (`BlockModification_unit_test`)

- a `Block` that no one listens to any longer tells each sub-`Block` whose
  father is another `Block`, i.e., that it has borrowed (as a
  `ScenarioReductionBlock` does with a `TwoStageStochasticBlock`, or a
  `MasterProblemBlock` with an easy component given back), whether anyone
  listens to its father (`sons_not_there()`), rather than that no one
  does: when the last `Solver` of the borrower was unregistered, the
  borrowed sub-`Block` was silenced while its father still listened, and
  `Block::add_Modification()` dropped its `Modification`;
  `BlockModification_unit_test` checks it

- Any factory made with the macros `SMSpp_insert_in_factory_cpp_*`, those
  of the modules included (e.g., of `NetworkData`, `Stepsize`, `Deflection`
  and `ScenarioGenerator`), can load the plugin that registers a class it
  does not hold, by calling `SMSpp_find_or_load()` on its map, whose new
  parameter `resolve` leaves out `SMSpp_resolve_class()` for a caller that
  only asks whether a name is a class; the macros record each class they
  register by `SMSpp_record_class()`, whatever its factory, and
  `smspp_plugin_names` writes in the table of a plugin the classes that
  loading it adds to `SMSpp_recorded_classes()`, so that the table names
  also the classes of the factories of the modules (`ACNetworkData`,
  `Polyak`, `DiscreteScenarioSet`, ...), which it left out
  (`PluginFactories_test`); `ComputeConfig` takes the token after an
  override block as its extra `Configuration` also when the class is in a
  plugin not loaded yet, which it took as the next item of the enclosing
  container

- The factories of `Configuration`, `Solution`, `Change` and `State` load
  the plugin that registers a class they do not hold, and otherwise say
  which module has it, as those of `Block` and `Solver` do, by
  `SMSpp_find_or_load()` of `SMSFactory.h`, which all six now call;
  `smspp_plugin_names` lists in the table of a plugin the classes of all
  six factories, which have `get_factory_names()`: a program that read a
  `:Solution`, a `:State` or a `:Configuration` of a module that it does not
  link (e.g., `UCBlockSolution`, `BundleSolverState`) before any `:Block` or
  `:Solver` of that module did not find it (`PluginFactories_test`, which
  also checks that a class is taken from the first directory of the search
  path whose tables name it).

- `LagBFunction` with `intPushCostToOwner` 1 computes the weights of the
  `Objective`s of the `Block`s of its inner `Block` again, after a
  `BlockWeightMod`, along the sub-`Block`s of each one, as in
  `set_inner_block()`, rather than along `get_f_Block()`, which a `Solver`
  of the inner `Block` may have changed meanwhile: a change of a weight
  threw `std::out_of_range` while a `LagrangianDualSolver` inside the one
  of the `LagBFunction` computed, holding its components under
  `LagBFunction`s of its own, and while a `BendersDecompositionSolver` of
  the inner `Block` had its subproblems under its `BendersBFunction`s,
  i.e., also in between two `compute()`

- `smspp_copy_runtime()` copies, with the DLLs of a program built against
  an installed core, the map of the classes of the installation and the
  `channels.tsv` next to it into the subdirectory `smspp` of the directory
  of the program, where the copy of the core looks for them: on Windows,
  `SMSpp_resolve_class()` found no map,
  which is in `<libdir>/smspp`, for a program with the core copied next to
  it, and said nothing on a class of a module that is not there
  (`PluginBuildDir_test`).

- The core built alone as a DLL (`BUILD_SHARED_LIBS`, out of the umbrella)
  exports all its symbols (`CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS`, as the
  umbrella sets it), so that MSVC writes its import library `SMS++.lib`:
  without it, nothing could link the core (`PluginBuildDir_test`).

- `R3BSolver` makes the R3 `Block`, `BlockConfig`-ures it and registers its
  `Solver` while the original `Block` is `read_lock()`-ed with the identity
  of the `Solver` (nothing is taken if it owns the `Block` already), since
  another thread changing the `Block` meanwhile raced with the copy, or
  mapped its `Modification` into an R3 `Block` not yet complete;
  `std::runtime_error` is thrown if the lock cannot be taken, as when
  another entity of the same thread holds the `Block`

- `MasterProblemBlock` changes the father of an easy inner `Block` and of
  the hosted `Block`, when it registers them and when it gives them back,
  under the lock of that `Block`, since whoever changes it in another
  thread reads its father in `add_Modification()`; if the `Block` is held
  in the calling thread already, no other thread can be changing it

- `NcMemFile` holds an `NcLock` from the opening of the file to its
  closing, and so do the functions of `Block`, `Configuration`, `Solution`,
  `State` and `Change` that open a file by its name: netCDF-C is not
  thread-safe, whatever HDF5 is, and the threads of a `Solver` that read or
  wrote netCDF at the same time (say, those of
  `BendersDecompositionSolver` copying `UnitBlock` by `get_R3_Block()`, or
  the components of an `InvestmentBlock` each simulating an `SDDPBlock` on
  copies) raced in it

- `AbstractBlock::set_size_variable()` puts the rows that it adds for an
  object of a sub-`Block` of the mirrored `Block` (a side of a bound, the
  bounds of a unitary `ColVariable`, a fixing, the lower side of a ranged
  row) in the copy of that sub-`Block`, not in the mirror itself, where a
  `Solver` multiplied their terms by the constraints weight of the
  sub-`Block`: in the sized copy of an easy component that
  `MasterProblemBlock` makes with bit 4 of `intDoEasy`, a sub-`Block` of
  `k` copies of a unit was bounded as a single copy, and so was the bound
  of the master; `AbstractBlock_test` checks the rows of the sized copy of
  a sub-`Block` of weight 2

- `AbstractBlock::mirror_forward_Modification()` follows a `BlockWeightMod`
  of a `Block` of the mirrored subtree, setting the weights of its copy,
  which issues a `BlockWeightMod` of its own: a change of the weights of a
  sub-`Block` of an easy component after the first `compute()` made
  `MasterProblemBlock` drop the sized copy that bit 4 of `intDoEasy` puts
  in the master and solve the inner `Block` in its place; the weights of a
  `Block` copied into an ancestor, and those of a copy with a `Solver`
  that cannot take the change, are still not followed; `AbstractBlock_test`
  checks a change of the weights after a `compute()`

- `compute()` of `R3BSolver` holds the mutex of the `Solver` until it ends,
  a throw included, so that a call from another thread waits for it

- with `intPoolSides` 1, an entry of the global pool of `LagBFunction`
  whose moved `Solution` cannot be written in the inner `Block`, a fixed
  Variable having another value, is put back as it was, with its constant,
  its convexified flag and its subgradient caches; before, only its
  `Solution` was, the rest being left empty, so that the entry, purged
  then, reached the handlers of `eColumnPurged` with constant 0 (say, to be
  given back by `restore_purged_solutions()` with a wrong linearization),
  or, if it stayed, kept constant 0; `LagBFunction_unit_test` checks both

- `LagBFunction::set_par()` keeps by index a parameter of the inner
  `Solver` given by index while the `BlockSolverConfig` of
  `set_lazy_inner_BlockSolverConfig()` is still to be applied, and the
  `Solver` that this installs gives it its name, as for one given by name,
  and meanwhile `*_par_str2idx()`, `*_par_idx2str()`, `get_*_par()` and
  the like do not ask the `Solver` that the inner `Block` already has, so
  that a name is not turned into an index of it either; before, that
  `Solver` gave the name, which may be that of another parameter, or of
  none, when it is of another class; `LagBFunction_unit_test` checks it

- `LagBFunction::set_ComputeConfig()` keeps a parameter given by a name that
  neither the `LagBFunction` nor `C05Function` know while there is no inner
  `Solver`, or while the `BlockSolverConfig` of
  `set_lazy_inner_BlockSolverConfig()` is still to be applied, as it does
  for one given by index, and the inner `Solver` gets it when there is one:
  if it does not know it, it ignores it when the `ComputeConfig` is relaxed,
  while `compute()` throws when it is not, as `set_ComputeConfig()` does
  with an inner `Solver`; before, it was dropped with no message, as were
  the names that `BundleSolver` gives to each component
  (`vstr_C05_SPAR_Names`, `vstr_C05_EI_SPAR_Names`, the latter at each
  evaluation) before the first `compute()` of a `LagBFunction` whose inner
  `BlockSolverConfig` is applied then, as the ones of
  `LagrangianDualSolver`; `LagBFunction_unit_test` checks it

- The `Solver`s registered with a `Block` (`v_Solver`), and whether
  anyone listens to it from above (`f_at`, now a `std::atomic< bool >`),
  can be changed by a thread while others issue `Modification`s of the
  `Block` or of its sons: `register_Solver()`, `unregister_Solver()`,
  `unregister_Solvers()` and `replace_Solver()` change the list under a
  mutex of the `Block`, which `add_Modification()` and `concerned()` take
  to read it, and `anyone_there()` reads two atomic flags; before, the
  list and the flag were read with no lock while other threads, as those
  of `BendersDecompositionSolver` and the `anyone_there( false / true )`
  of `MasterProblemBlock` on the inner `Block` it shares, wrote them. A
  `Solver` that is unregistered and deleted is now deleted once out of the
  list, so that no other thread passes it a `Modification` any longer;
  `Concurrency_test` checks it

- The prefixes of the file names of `Block`, `Configuration`, `Solution`
  and `State` (`set_filename_prefix()` / `get_filename_prefix()`) are held
  by a `FilenamePrefix`, so that a thread may set one while others read
  it: the `std::string` was assigned while other threads could be reading
  it, and the reference returned by `get_filename_prefix()` changed under
  them; `Concurrency_test` checks it

- The core takes the list of a `FakeSolver` by the scoped
  `scoped_lock_Modification_list()`: the lock taken by
  `lock_Modification_list()` stayed set if an exception left the stretch
  before `unlock_Modification_list()`; `Concurrency_test` checks that the
  scoped lock is given back by an exception

- `LagBFunction::put_State()` tells the `Observer` that the linearizations
  of the old global pool are gone, by a `C05FunctionMod` of type
  `GlobalPoolRemoved` and an empty `which()`, when the pool had any, and
  not when it was empty, as it did: a `BundleSolver` given back a `State`
  was told only of the additions, and kept in its bundle the
  linearizations of the pool that the `State` had replaced;
  `LagBFunction_unit_test` checks it

- `test/makefile`, which builds with the makefiles the unit tests of the
  core that `test/CMakeLists.txt` builds, each from its `tests_*.cpp` (the
  folder had only `makefile-Module` and `ClassFactory/makefile`)

- `Solver::set_Block()` clears the queue of the `Modification` of the old
  `Block` under its active lock, while the threads that push into it raced
  with the clear

- The active lock on the queue of the `Modification` of a `Solver` is
  given back also when an operation under it throws: a `std::bad_alloc` of
  the `push_back()` in `Solver::add_Modification()` left the flag set, and
  every later call spun forever

- `BoxSolver::compute()` holds the mutex of the `Solver` by a
  `std::lock_guard`, so that the exceptions it throws (an `Objective` with
  no sense, a group of `Variable` that are not `ColVariable`, an
  alternative `Objective` of a type it does not support) no longer leave
  the `Solver` locked; `Misc_unit_test` checks it, and that
  `get_Solution()` of `Solver` and `CDASolver` neither unlocks a `Block`
  that it has not locked nor takes one from its owner

- `Block::lock()` and `Block::read_lock()` allocate what they need before
  they take anything: `lock()` the flags of `lock_sub_block()` (which takes
  them from its caller) before it owns the `Block`, `read_lock()` the record
  of its thread in the map of the readers before the access to the map,
  giving the access back and trying again when it finds that it needs one,
  so that a `std::bad_alloc` cannot leave the `Block` taken, nor the others
  spinning on the access to the map

- `Block::lock()` and `Block::read_lock()` give back what they have taken
  when they throw (say, a `std::bad_alloc` in `lock_sub_block()` or in the
  map of the readers, or a `lock()` of a sub-`Block` that throws): the
  `Block` and its sub-`Block` are left as they were before the call, while
  they stayed locked forever, and `read_unlock()` that finds no read-lock of
  this thread gives back the access to the map of the readers before
  throwing, which it kept, so that every later lock spun forever;
  `tests_AbstractBlock` checks it

- `Solver::get_Solution()` and `CDASolver::get_Solution()` give the lock of
  the `Block` back also when writing the solution throws, take none (and so
  give none back) when the `Solver` owns the `Block` already, where they
  gave back the lock of its owner, and throw `std::runtime_error` when the
  `Block` cannot be locked; `BendersBFunction::compute()` unlocks the inner
  `Block` also when updating the constraints throws

- `Block::unlock()` forgets the thread of the owner: the one of a former
  owner stayed recorded, and a `lock()` or `read_lock()` from that thread,
  in the instant between the ownership taken by a new owner (of another
  thread) and its thread recorded, failed as if the `Block` were owned in
  its own thread, rather than waiting, which with a pool of threads that
  take turns on the same `Block` could happen at any time; `BlockLock_test`
  holds the instant open by a sub-`Block` whose `lock()` pauses

- `MasterProblemBlock` counts once the constraints weight of an easy
  component, which was squared in the coupling rows and made the bound
  wrong; `add_easy_coupling()` also replaces the coefficients that have
  changed

- `C05SumFunction::compute()`, when it computes the members together and
  one of them throws (the one it runs itself or one run on another thread),
  rethrows the exception only after every member that has been started has
  ended: before, it returned while the others were still computing their
  Block, which a future of a pool (as those of the member runner of
  `ParallelBundleSolver`) does not wait for when destroyed;
  `tests_C05SumFunction` checks both cases

- `Observer::release_channel_name()` gives back the active lock on the names
  of the channels by a scoped guard, so that a `std::bad_alloc` of the
  `insert()` it does under the lock no longer leaves the lock taken and
  every later call spinning forever

- `BoxSolver` keeps the sense of the Objective in a `signed char`, whose -1
  says that it is still to be computed: in a `char`, which is unsigned on
  arm64, -1 was 255, the sense was never computed and every Block was
  maximized, so that the bounds of the box of a minimization were wrong

- the dual `MasterProblemBlock` under `kLevel` with lambda fixed to 1 [see
  `is_lambda_fixed()`] is the proximal one with the t of `set_t()`, the
  quadratic term of z being - t / 2 || z ||^2 instead of - 1 / 2 || z ||^2
  in `generate_dual_objective()`, `set_x_bar()`,
  `append_coordinate_objective()` and `remove_initial_level_objective()`,
  `set_t()` changing it, `get_step_scale()` being t omega and
  `get_d_vector()` - t z*: the master had the step scale 1 + r whatever t,
  so that the noise reduction of the solver driving it could not change
  its solution

- `C05SumFunction` keeps to its own entries in the global pools of its
  members, which it shares with the other `Solver` of their `Block` and
  with other groups on them: the entry of member h in the linearization i
  of the group has name i in the pool of h if h has nothing there, else
  the first name h has nothing at (the pool growing by half if full), and
  the group records it; the Modification of a member concern the group
  only through its entries, while a linearization of the group was the sum
  of whatever the members held under its name, so that a group only
  registered on the `Block` deleted from every member, with no
  `Modification`, the name another `Solver` had deleted from one, and the
  other `BundleSolver` on the same components stopped with "invalid
  linearization name" (`aggregation_test` with a group next to the other
  9, `LagBFunction_test` with a `BundleSolver` with `dblCmpAggr` next to
  one without); the members issue the `Modification` of the changes the
  group makes to their pools also under `eNoMod`, i.e., with `eNoBlck`,
  since the others reading them have to see them; the destructor gives
  the `Observer` of a member back also when a later group holds the group
  as that `Observer`, whatever the order in which they are destroyed;
  `C05SumFunction_test` checks a pool shared with another user and two
  groups on the same members

- the global pool of `LagBFunction` follows every Variable and Constraint
  added to or removed from the inner Block, by a Modification issued alone
  or nested at any depth in a `GroupModification` (a removal issued in a
  channel, say), abstract or physical alike [see
  `Modification::changes_structure()`]: each Solution is passed to
  `Solution::adapt()` for each of them in the order they were issued, and
  only then checked; before, only a removal of dynamic `ColVariable` issued
  alone was, so that after one in a channel the values of the removed
  Variable were written on those that took their place, and the entry was
  kept on a point that was nobody's, or deleted; the removal of a
  Constraint, which does not ask the check, adapts the pool all the same

- `QuadFunction::is_convex()` and `is_concave()` follow the changes of the
  diagonal made by `modify_term()`, `modify_terms()` and `add_variable[s]()`
  of `DQuadFunction`, and by `clear()`, which once left the convexity found
  before the change (a QuadFunction made nonconvex by a negative diagonal
  term still said convex), and those of `add_variables()` and
  `add_nd_term()` of `QuadFunction` with no `Observer`; a zero Hessian is
  both convex and concave; `DQuadFunction` has the protected field
  `f_quad_changed`, set by every method that changes the quadratic part,
  for a derived class that keeps something computed out of it

- `QuadFunction::modify_term( i , j , ... )` and
  `get_quadratic_coefficient( i , j )` on a Variable added by the
  `add_variable[s]()` of `DQuadFunction`, which read and wrote past the
  matrix of the off-diagonal terms

- `smspp_plugin()` installs the table of a plugin as `OPTIONAL`, since a
  cross build writes none and its install failed

- `BoxSolver.h` includes `Block.h`, and `ThinVarDepInterface.h`
  includes `SMSTypedefs.h`, whose `Block` and `Inf()` they use: neither
  compiled when included first

- with `intNoSol`, a `Modification` that may shrink the feasible region of
  the inner `Block` empties the global pool of `LagBFunction`, which has no
  `Solution` to check, and the `LagBFunctionMod` it issues now has type
  `GlobalPoolRemoved` with an empty `which()`, i.e., all the
  linearizations; it had type `NothingChanged`, which let the `Solver`
  above keep in its bundle the linearizations the pool no longer had;
  `LagBFunction_unit_test` checks it

- `LagBFunction` keeps the constants of its global pool in step with the
  weights of the `Objective` of the `Block`s of its inner `Block` [see
  `BlockWeightMod`]: they are multiplied by the common ratio when all the
  weights change by the same one, as when the weight of the inner `Block`
  changes, and are otherwise computed again at the point of each entry, a
  combination of points that cannot be updated exactly being deleted. They
  kept the old weights, so that a `Solver` that keeps its bundle from a call
  to the next one, as `BundleSolver` with the default `intRstAlg`, read the
  new coefficients with the old constants and ended with a wrong bound
  (e.g., a `LagrangianDualSolver` of a `UCBlock` after
  `UnitBlock::replicate()`); `reweight_test` of `LagrangianDualSolver`
  checks it

- `LagBFunction` follows a change of a Lagrangian term of a `Variable` of a
  sub-`Block` of its inner `Block` (with `intPushCostToOwner` 1) in the
  costs of that sub-`Block`: it copied them over those of the inner `Block`,
  and `compute()` then read out of bounds

- `LagBFunction::set_par( intPushCostToOwner )` on a function whose inner
  Block holds the Lagrangian costs gives the Objective back its original
  costs before the costs are rebuilt for the new choice, and rebuilds them
  with the Lagrangian term: it took the Lagrangian costs as the original
  ones, lost the columns of the Lagrangian term and kept the positions of
  the old Objectives, so that the values were wrong (and, from 0 to 1, read
  out of bounds); `LagrangianDualSolver::set_par( intPushCostToOwner )` and
  `vintWhichPushCost` on a registered Block reached it

- `LagBFunction` keeps all the parameters given for its inner Solver and
  gives them all to a new one (another `intInnrSlvr`, a new
  `BlockSolverConfig`, the one of `set_lazy_inner_BlockSolverConfig()`),
  which got only those given after it; those given by index when there is
  no inner Solver are kept until there is one, and were lost; `get_*_par()`
  reads a value given and not yet passed, and read that of the Solver

- `LagBFunction::set_par()` of a NaN `dblUpCutOff`, `dblLwCutOff` or
  `dblAbsAcc` after a value gives the inner Solver back no cutoff and no
  absolute accuracy, and left it the old ones

- `BendersBFunction` takes a `Solver` of the inner `Block` for the one of
  the last solve only if `Block::get_Solver_version()` is also the same:
  a new `Solver` at the address of a deleted one (as the recovery `Solver`
  of `BendersDecompositionSolver`) got only the changed parameters, and
  `compute( false )` could give the status of the old one without solving;
  any other `Solver` registered in the inner `Block` and then unregistered
  (as one of `SDDPSimulationSolver`) makes it look new as well, which costs
  a solve and the parameters given again, not a different result

- `LagBFunction` takes its inner `Solver` for the one it last gave the
  parameters only if `Block::get_Solver_version()` of the inner `Block`
  is also the same (the `BoxSolver` of the Lipschitz constant, which comes
  and goes, aside): a new `Solver` at the address of a deleted one did not
  get them; any other `Solver` registered in the inner `Block` and then
  unregistered (as one of `SDDPSimulationSolver`) makes it look new as
  well, which costs the parameters given again, not a different result

- `BendersBFunction` writes NaN as all the dual values of the inner `Block`
  before asking them, and a dual value that the `Solver` has not written
  makes `compute()` return `kError` with no diagonal linearization if the
  linearization reads it (a row of the mapping, or any `Constraint` when
  the constant is computed out of the dual values, bit 0 of `intLinComp`
  off): with a `LagrangianDualSolver` whose component is solved by a
  `Solver` that gives no dual values (a DP, an integer MILP) the constant
  of the cut, and the dual directions of the feasibility cuts, were made of
  the dual values of another evaluation; NaN was written, and checked, only
  in the rows of the mapping. A linearization whose constant comes from the
  bound and whose other dual values are not all there is stored in the
  global pool with its coefficients, as the no-good cuts are; a dual
  direction with a NaN left is no dual direction, and the vertical
  linearization comes from the rows with lhs > rhs, the phase one or the
  no-good cuts (`kError` if none can be there); the cut of the rows with
  lhs > rhs takes 0 as the dual value of the other rows, rather than what
  the inner `Block` held

- a parameter given to `BendersBFunction` for the `Solver` of its inner
  `Block` (`intMaxIter`, `dblMaxTime`, the accuracies, the cutoffs) before
  the inner `Block` has a `Solver`, or before a `BlockSolverConfig`
  replaces it, reaches the `Solver`, and is read back as it was given;
  `set_par()` threw with no `Solver`, `set_ComputeConfig()` gave the
  parameters to the `Solver` that its `BlockSolverConfig` then replaced,
  a reset of the parameters with no `Solver` threw, and so did
  `get_int_par()`, `get_dbl_par()` and `get_ComputeConfig()`; the
  parameters are kept when `intSolverIndex` changes or another `Solver`
  replaces the one of the inner `Block`, and the new `Solver` gets them
  all, `dblAbsAcc` and the cutoffs included; one of the `:Solver` itself,
  given by index or by a name that `BendersBFunction` does not know while
  the inner `Block` has no `Solver`, is kept for the `Solver` to come, as
  in `LagBFunction`, which ignores a name it does not know if the
  `ComputeConfig` is relaxed, while `compute()` throws if it is not

- `BendersBFunction::set_par( dblUpCutOff , NaN )` (or `dblLwCutOff`) is no
  cutoff, which the `Solver` of the inner `Block` is given as +INF (-INF):
  it was given NaN divided by the weight

- `BendersBFunction::compute( false )` at the same point solves the
  sub-Block again when a parameter has been given to its Solver (an
  accuracy, a cutoff or a time, as a `BundleSolver` does before evaluating
  a point again), when the sub-Block has changed or when its Solver is
  another one, and it does also after a stop on a limit or an error; it
  returned the status of the last solve whenever the point had not
  changed, so that the tighter accuracy never reached the Solver

- In the primal doubly stabilized `MasterProblemBlock`, `get_z_vector()`
  and `get_aggregated_alpha()` were not divided by the mass 1 + eta of the
  rows, as they are in the dual form: they are now - d* / t~ and the
  normalized error [see `get_step_scale()`]

- `LinearFunction::compute( false )`, `DQuadFunction::compute( false )` and
  `QuadFunction::compute( false )` kept the value of the last call after a
  change of the coefficients, of the constant term or of the active
  Variable: a flag set by every method that modifies the Function makes
  them compute it anew

- `QuadFunction::compute( false )` after `compute( true )` gave the diagonal
  part of the value only, and `get_lower_estimate()` and
  `get_upper_estimate()` always did, the `QuadFunction` keeping its value
  in a field of its own that hid the one of `DQuadFunction`: the value is
  that of `DQuadFunction`, off-diagonal part included

- `QuadFunction::remove_variable()` and `remove_variables()` issued only the
  Modification of the diagonal part, so that an Observer keeping the
  quadratic coefficients (`CPXMILPSolver`, `GRBMILPSolver`) kept the
  off-diagonal terms of the removed Variable: before it, one
  `QuadFunctionModSbst` per such term is issued, with `delta()` minus its
  coefficient

- `C05SumFunction::get_dbl_par()` gave for `dblAbsAcc`, `dblAAccLin` and
  `dblAAccMlt` the share of the first member: it gives the value given to
  the sum

- `get_FiBLambda()` of the dual `MasterProblemBlock` with the trust region
  was off by r t || z* ||_1 with a global lower bound whose row has mass r:
  it is now < z* , d* > - Sigma*, as v*[k] of each component

- `get_FiBLambda()` of the primal `MasterProblemBlock` is not below the
  global lower bound: a Solver of the master that gives the v^k of the
  pieces alone, with the row of the bound active above them, as
  `BDMinQuadSolver` does, made v* smaller than the model and Sigma* off
  by r times the difference

- `get_lambda()` of the primal `MasterProblemBlock` in pure level was
  1 - r, while the mass of the rows of each component is eta - r, which the
  dual form gives: `get_gamma()` and the aggregate of the rows read it

- `MasterProblemBlock::get_FiBLambda( k )` takes k as the index among all
  the components, as `BundleSolver` gives it, where it took it as the
  index among the hard ones: with an easy component before a hard one the
  predicted decrease of the hard one was +INF, or that of another one

- `MasterProblemBlock::set_reference()` keeps the reference value of a
  component whose new one is not finite (a centre whose value is not known
  yet, a component found unbounded), where it made the stored constants of
  its rows NaN

- `MasterProblemBlock::get_gamma( k )` in the primal master is 0 where the
  bound of v^k is not active, and otherwise lambda less the multipliers of
  the diagonal rows, also with a global lower bound row (lambda = 1 - r):
  it was 1 less those multipliers, i.e., r, or the errors of the dual
  values, which times F_k( x_bar ) - LB^k lowered the constant of the
  aggregate

- `MasterProblemBlock::get_aggregated_alpha( k )` with k >= 0 in the primal
  master is < z*[k] , d* > - v*[k], divided by the mass of the rows as
  `get_aggregated_subgradient( k )` is, where it subtracted lambda v*[k] as
  if z*[k] were not divided, which with lambda other than 1 gave neither the
  raw nor the normalized error

- the Doxygen of `MasterProblemBlock` says what the code does:
  `get_aggregated_alpha()`, `get_raw_aggregated_alpha()`,
  `get_raw_aggregated_alpha_with_LB()`, `get_z_vector()` and
  `get_aggregated_subgradient()` on the mass they divide by and the form
  they work in, `has_pinned_empty_cmp()` on the normalization
  lambda + r - omega = 1, `set_f_lev()` on the sign of the level term,
  `set_x_bar()` on what it moves in the primal master, `set_linear_part()`
  on the term lambda b_j of the coupling rows, `set_C()`, which a caller
  that translates the bounds itself need not call, `set_v2_form()` on the
  constants of the iterate form, and the stabilizations that
  `CreatePrimalMP()` and `CreateDualMP()` build, #kNone included; that of
  `C05SumFunction::set_member_runner()` gives the thresholds, 10^-3 s
  without the pool and 10^-5 s with it, of the parallel evaluation

- the aggregate z* of `MasterProblemBlock::get_z_vector()` under the trust
  region in the primal form multiplies the aggregates of the hard
  components by the mass of their rows, by which they are divided, where it
  took them divided, so that it is right also when the global lower bound
  row takes some of the mass

- `BendersBFunction` computes the coefficients and the constant of a
  linearization when it stores it in the global pool and keeps them with
  it, so that a linearization read by name is the one that was stored;
  before, when the `Solution` of the inner `Block` held no dual values
  (e.g., a `ColVariableSolution`), every linearization of the pool was read
  as the one of the last solve. They are computed again out of the
  `Solution` only after a change of `A`, of `b`, of the sides or of the
  active Variable, `set_mapping()` included, which kept the constants of the
  old mapping; the no-good cuts, stored with their coefficients alone, keep
  them until they are deleted

- `MasterProblemBlock::get_FiBLambda()` and `get_aggregated_alpha()` give
  the value of an easy component with the weight of each `Objective` of its
  inner `Block` as seen from the master [see `Block::get_objective_weight()`],
  as its `:Solver` does, while they ignored the weights (since SMS++ 0.9.0);
  the weights are read from the inner `Block` down, so that they do not
  throw when the inner `Block` has been registered by the master of another
  `Solver` after this one, which is then its father

- `BoxSolver`, `DQuadFunction`, `PolyhedralFunction`, `C05SumFunction`,
  `LagBFunction`, `BendersBFunction`, `FRealObjective`, `FRowConstraint`,
  `R3BSolver` and `Solver` keep in view all the `set_par()` and
  `get_*_par()` of their base, by index and by name, which those they
  redefine hid when the class is the static type of the call (e.g.,
  `set_par( "intMaxIter" , 5 )` did not compile); a double given by index to
  a `BoxSolver` or a `DQuadFunction`, which only redefine the int version,
  was converted to int (e.g., `set_par( CDASolver::dblRelAcc , 1e-7 )`
  passed 0 to it). `LagBFunction` and `BendersBFunction` also keep in view
  the `Block::print()` they do not redefine

- `LagBFunction::global_pool_to_block()` writes into the inner Block only
  the values of its Variable and keeps the dual values of its Constraint,
  read with a `RowConstraintSolution` before the write and written back
  after it: those in the Solution of the pool were never computed for it,
  and written by `LagrangianDualSolver::get_var_solution()` they replaced
  those just written by `get_dual_solution()` (e.g., zero prices of the
  lines in an `InvestmentFunction` over a `LagrangianDualSolver`, which then
  never invested in lines)

- `cmake/FastFlow.cmake` fetches FastFlow at a fixed commit, the one that
  the release tarball and the port of the umbrella carry, rather than at
  the head of its `master`, so that two builds configured on different
  days use the same FastFlow.
- `LagBFunction` gives back the lock of the inner `Block` and stops ignoring
  the `Modification` also when an exception (e.g., a `std::bad_alloc` while
  the new Lagrangian costs are written) crosses `compute()`,
  `serialize()` or the flush of the new `Variable` of the objective, so that
  the next `Solver` can lock the `Block`; `cleanup_inner_objective()` puts
  back the original costs also when such an exception stopped their writing
  half-way

- `NcDeferredPuts` keeps its nesting and its deferred data in
  `SMSnetCDF.cpp` rather than in inline functions, so that a program
  linked with the shared libraries of Windows has one copy of them: with
  one per DLL, the data that a `write_stacked()` within an
  `NcDeferredPuts` of the caller wrote into a part was written after the
  part was closed, and `NetCDF_test` ended in `NcBadId`

- `LagBFunction::compute_Lipschitz_constant()` tests whether the opposite
  value of the inner `BoxSolver` is infinite, where it tested the value
  twice, so that an unbounded side of a box now gives an infinite constant

- the Doxygen of `Block` says that the mirror of `AbstractBlock` is a
  general R3 Block of any `Block`

- the documentation of the `_t` macros of `SMSFactory.h` no longer says
  that a class name containing commas must be enclosed in parentheses: the
  macros take the name as a variable number of arguments, as the
  registration of `SimpleConfiguration< std::pair< int , int > >` in
  `Configuration.cpp` shows, and extra parentheses are only accepted;
  the non-template macros do not accept them, since they paste the name
  into that of `SMSpp_force_load_<ClassName>`, and the documentation of
  `new_Block()`, `new_Solver()`, `new_Configuration()`, `new_Solution()`,
  `new_Change()` and `new_State()`, which told to register a name with
  parentheses by `_cpp_0` or `_cpp_1`, now points to the `_t` macros

- The Doxygen of `Function::dblAbsAcc` gave the test with `dblRelAcc`,
  that of `C05Function::dblAAccLin` called it an error on a reported
  solution, and that of the double parameters of `LagBFunction` said
  there were none while `dblCostTol` is one; that of
  `LagBFunction::set_par( double )` said that `dblAbsAcc`, `dblUpCutOff`
  and `dblLwCutOff` reach the `Solver` of the inner `Block` as they are,
  while they are divided by the weight of its `Objective`.

- The Doxygen of `RelaxationSolver::branch()` said that the returned
  vector is never empty, while an empty one is allowed (and used by
  `BranchAndXSolver` as a leaf) after a `compute()` that has solved the
  node; it also states the covering that the children have to satisfy.
- `Block::read_lock()`, after sleeping on the mutex held by a read-write
  lock of another thread, kept the mutex while trying again, and locked it
  a second time from the same thread: it now releases it at once, as
  `lock()` does when its retry fails

- `Block::map_back_Modification()` by default sought the Block of the
  `Modification`, which is one of the R3 Block, among the sub-Block of
  this, hence it never mapped anything; it now seeks it among the sub-Block
  of the R3 Block and asks the sub-Block of this in the same position

- `Block::is_sol_feasible()` and `Block::is_sol_optimal()` saved the state
  of the Block with `get_Solution()`, which follows the `BlockConfig` and
  may hold less than the `Solution` checked, leaving in the Block the part
  it did not hold; the state is now read by a copy of the checked
  `Solution`, so that all it writes is put back

- `LagBFunction` gave its inner `Solver` the cutoffs c / W, while its value
  is W v + y b: with constant terms in the relaxed rows the cutoffs are now
  ( c - y b ) / W

- `LagBFunction::set_par()` refuses an `intLPMaxSz` that is not positive
  and a negative `intGPMaxSz`, as `BendersBFunction` does; the message of
  `BendersBFunction` for `intLPMaxSz` says "must be positive"

- `LagBFunction::get_upper_estimate()` with no inner `Solver` returns + INF,
  nothing being known of the value, instead of - INF
- the vertical linearization that `BendersBFunction` gives out of its phase
  one had the coefficients of the unbounded dual direction of the Solver,
  when there was one, with the constant of the phase one:
  `store_linearization()` and `write_dual_solution()` wrote the direction
  over the dual solution of the phase one

- `AbstractBlock::print()` with a verbosity level dereferenced the null
  Objective of an `AbstractBlock` that has none

- `BendersBFunction::set_par( intGPMaxSz )`, when it shrinks the global
  pool, reports in its `GlobalPoolRemoved` the names from the new size to
  the old one; their number was taken after the resize, hence it was 0 and
  the empty `Subset` meant all of them

- `C05SumFunction::delete_linearizations()` with `ordered == false` sorts
  the names, as the other `C05Function` do, before handing them to the
  members and to the `C05FunctionMod` it issues, which wants them in
  increasing order: the eager deletion of `BundleSolver` with the
  components gathered in groups (`dblCmpAggr > 0`) gave them in the order
  of the bundle, which in a build with the assertions threw "unordered or
  repeated which" and in Release reached the Observer unordered

- `LagBFunction` writes as 0 a Lagrangian cost `c_i + sum_k y_k a_ki`
  within the rounding of its own terms, i.e., not above
  `(n + 1) eps (|c_i| + sum_k |y_k a_ki|)` for n terms, so that a
  cancellation no longer reaches the `Objective` of the inner `Block` as a
  coefficient of the order of 10^-13, which the master problem of a
  bundle method with the easy components took as a cost;
  `LagBFunction_unit_test` checks it on a cost of the order of 2^-51

- `MasterProblemBlock::solve_master()` reads the point at which any cutoff
  has stopped the `Solver`, if it is feasible, and returns `kCutOff` with
  no solution read when the `Solver` has none, i.e., when its bound has
  reached `dblUpCutOff`: with the cutoff of `set_improvement_cutoff()` set
  that was a `kError`

- the `load()` of a meta-configuration refuses a negative or unreadable
  number of entries and a key without its Configuration, and deletes the
  Configuration of a key given twice, and those of the map it empties with
  a count of 0, instead of leaking them.

- `LagBFunction::has_linearization()` gives a diagonal linearization only if
  the solution of the inner Solver is feasible [see
  `Solver::is_var_feasible()`]: c x^* + y ( A x^* + b ) bounds the
  Lagrangian function only for a feasible x^*, and a LagrangianDualSolver as
  inner Solver, stopped at a target, has a convexified solution that
  violates the relaxed Constraint, whose "linearization" cut the function;
  a LagrangianDualSolver over LagBFunction whose inner Solver is in turn a
  LagrangianDualSolver, with targets and without easy components, then
  stopped with an inexact oracle at a wrong value

- `BendersBFunction` gives the CDASolver of its sub-Block `dblAbsAcc`,
  `dblUpCutOff` and `dblLwCutOff` divided by `inner_weight()`, the cutoffs
  swapped with a negative weight, and `get_dbl_par()` gives them back
  multiplied by it: they are in the units of the function, whose value is
  the weight times that of the sub-Block, and with a weight other than 1 a
  `BundleSolver` setting the targets of the components stopped the
  subproblems at a wrong cutoff

- `BendersBFunction::get_lower_estimate()` and `get_upper_estimate()` give
  the lower and the upper bound of the Solver of the sub-Block, times
  `inner_weight()`, instead of both its value: the lower estimate was the
  upper bound of the Solver, above the value when the Solver stops before
  optimality, as at a cutoff or at a loose accuracy

- `put_State( State && )` of `LagBFunction` moves the Solution of the
  `LagBFunctionState` out of the one it is given also when compiled by
  MSVC, which made of the `dynamic_cast` to an rvalue reference a copy of
  it, so that the `LagBFunctionState` deleted the Solution that the
  `LagBFunction` held and `NetCDF_test` died of a corrupted heap; the
  same cast of `PolyhedralFunction` and `BendersBFunction`, which only
  copied what they meant to move, is to an lvalue reference as well, and
  a `LagBFunctionState` can no longer be copied

- `BoxSolver` refuses with `std::invalid_argument` an Objective, or an
  alternative Function, that is a `QuadFunction`, which it took for the
  `DQuadFunction` it derives from, leaving out its off-diagonal terms and
  answering for a problem other than the given one; `Misc_unit_test`
  checks it

- the lazy reference of the dual master problem of `MasterProblemBlock`
  [see `set_xref_tol()`] gives the same problem as the plain displacement
  form: the linear term on z is sgn ( x_bar - x_ref ), not its opposite,
  which moved every cut by twice the residual, and the box, the linear
  constraints and the easy components are written at x_ref as the cuts
  are, since z also aggregates them and the term moved them by
  x_bar - x_ref; with vertical rows, moved by 2 ( x_bar - x_ref ), and the
  box, moved by half as much, the master could have no point, and a
  `BundleSolver` with `dblMPXRefTol` gave - INF. While there is a linear
  part, x_ref is re-aligned to x_bar at every move of it, the term having
  no place on lambda; the battery of `MasterProblemBlock` of the tests
  compares the dual master problem with and without the lazy reference

- `MasterProblemBlock::set_global_LB()` of the primal master issues its
  `MasterProblemLowerBoundMod` only if someone reads the physical
  representation [see `Observer::anyone_there_for()`], as that of the dual
  master does, rather than whenever anyone listens

- `MasterProblemBlock::clear()` forgets the quadratic 0-th component and the
  integer coordinates, which a master built again after it kept, and which
  `set_zeroth_quadratic()` and `set_integer()` then took as already given
  when given the same values again

- the factories of `Configuration`, `Solution`, `Change` and `State`, and the
  methods factories of `Block`, are read under the shared lock of the
  factories [see `SMSpp_factory_mutex()`], as those of `Solver` and `Block`
  already were, since the loading of a plugin writes them under the
  exclusive one

- `UpdateSolver::add_Modification()` unlocks the R3 Block also when the
  mapping of the Modification throws, the exception being passed on

- `MasterProblemBlock::SetDim()` empties the box of the previous master,
  which `set_box()` read beyond its end when the new master has more
  variables

- `LagBFunction::map_active()` with `ordered` true maps each of the given
  `Variable` to its index among the active ones, as
  `ThinVarDepInterface::map_active()` does, rather than mapping every active
  `Variable` to the position where it would be among the given ones, which
  gave wrong indices, or threw, when they were not all of them

- `SMSppPluginTable.cmake` runs `smspp_plugin_names` with OpenBLAS on one
  thread: a plugin linked to OpenBLAS started one thread per core when the
  tool loaded it, and under a limit on the address space (`ulimit -v`) of a
  machine with many cores the buffers of those threads did not fit and the
  tool, and with it the build, hung

- the test of the Modification of concern to a Solver no longer reads the
  list of a Solver after unregistering and deleting it, a read of freed
  memory that AddressSanitizer reported

- `MasterProblemBlock::clear()` destroys the rows of the local branching
  before the columns they are written on, as it does with the other rows:
  they outlived it, and the destructor of a `MasterProblemBlock` with binary
  coordinates threw, since each of those rows told a column that was not
  there any more that it was no longer active in it

- the Objective of `MasterProblemBlock` gives up its Function in `clear()`,
  is given a new one when the master is built again and goes with the
  `MasterProblemBlock`: a new Objective was made at every build and none was
  ever deleted, so that each of them stayed active in the `ColVariable` of
  the easy components, which belong to other Block, and a Solver that read
  them after the `MasterProblemBlock` was deleted, e.g., when its
  `BundleSolver` was detached from the Block, read freed memory

- The `LagBFunctionMod` that `LagBFunction` issues when an Objective of the
  inner Block changes by a constant has as `shift()` that constant times the
  weight of the Objective in the `LagBFunction`, by which its value and the
  constants of its global pool change, rather than the constant alone

- `GroupChange::apply()` leaves out of the undo `GroupChange` the null undo
  of a sub-`Change`, which applying or printing the undo dereferenced, and
  deletes the partial undo when a sub-`Change` throws

- `Block::register_method()` does nothing for a function already in the
  methods factory, also when the name is already there: it deleted the
  function of that name and then failed to replace it, leaving the name to
  a deleted pointer; a replaced function is deleted only after the
  replacement

- `LagBFunction` issues a `LagBFunctionMod` also for a
  `Modification` of the inner Block that only grows its feasible region (say,
  a variable no longer fixed), whose value changes even if no linearization
  is removed: its Solver kept the value found before the change, and a
  Lagrangian Dual solved again after only unfixings reported a bound of the
  restricted problem

- the rule of a C++20 module of `lib/makefile-mod` keeps the directory that
  follows each `-isystem`, which it dropped, leaving the `-isystem` to take
  the next `-I` (that of the headers of the core among them)

- `src/SMSpp.cppm` exports `memo_cast()`, `memo_pointer_cast()`,
  `DQuadFunctionModVarsRngd` and `DQuadFunctionModVarsSbst`, and no longer
  includes `BlockSolverConfig.h`, which `R3BSolver.h` includes

- `lib/makefile-c` links the threads, which FastFlow, whose headers it
  exports, uses directly, as the linker of clang under MSYS2 does not add
  them by itself

- the library links netCDF-C++ also where its configuration file names its
  target `netCDF::netcdf-cxx4` (e.g., vcpkg), and not `netCDF::netCDFCxx` as
  the find module of the core does.

- `smspp_copy_runtime()` separates the DLLs it copies by `?` and not by `|`,
  which `cmd.exe` took as a pipe, so that a program linked by the Ninja of
  MSYS2 failed after its link.

- FastFlow builds with MinGW-w64, for which it has no port of its own: it
  took Windows for MSVC, whose port clashes with the POSIX threads, the
  `<sys/time.h>` and the `<unistd.h>` of MinGW. Under MinGW it takes a branch
  as that of Linux, with the aligned allocation of Windows and the alignment
  macros of GCC [see `cmake/FastFlow.cmake`].

- `BendersBFunction` with a phase one [see `set_phase_one()`] takes as
  infeasible a sub-Block that its Solver says unbounded and the phase one
  finds infeasible, as a Solver of convex QPs may say for a sub-Block
  infeasible by less than its own tolerance: `compute()` returns
  `kInfeasible`, `get_value()` + Inf and the linearization is the vertical
  one of the phase one, where a bundle method stopped on a value - Inf

- `LagBFunction` updates the constants of the global pool kept under
  `intPoolExtMem` 0 for a change of the quadratic coefficients of the
  `DQuadFunction` in the Objective of the inner Block and for a change of
  the constant term of an Objective of the inner Block, which it updated
  for the linear coefficients only; a bundle on a Lagrangian dual whose
  quadratic costs are scaled no longer stops with its oracle found inexact

- `LagBFunction` updates the constants of the global pool when Variable are
  removed from a `DQuadFunction` in the Objective of the inner Block, which
  it left with the linear and quadratic terms of those Variable; the
  convexified linearizations are deleted or updated as for a change of the
  quadratic coefficients [see `intPoolQuadMem`]

- `LagBFunction` handles a change of the costs of its inner Block when a
  Variable has been fixed after it at a value other than that of a
  linearization in the global pool, as a Solver that gives the inner Block
  back to its father while it does not need it hands it the Modification
  later (`LagrangianDualSolver`): the Solution of that linearization is no
  longer written whole, rather than `ColVariable::set_value()` throwing,
  and the fixing deletes the linearization, which threw in the second
  `compute()` of an `HQPSolver` with a `LagrangianDualSolver` and at its
  destruction

- the library is kept in whoever links it by a source that calls its
  `SMSpp_force_load_` function, the tests and the tools take the static
  libraries whole by the `WHOLE_ARCHIVE` feature of CMake and copy the DLLs
  next to them only where there are any, and the installed run-time path is
  the one of `smspp_install_rpath()`, with no test on the system or on the
  compiler [see `SMSppModule.cmake` of SMS++]; CMake 3.24 or later is needed

- the find modules of netCDF and netCDF-C++ look for the libraries of conda
  and vcpkg, and for their debug ones, on every system; getopt() is looked
  for in a library of its own only where the C library does not have it; the
  shim of FastFlow for MSVC is put in its header for Windows on every system

- `lib/makefile-OS` reads only the name of the system, for the default paths,
  and gives `-Wfatal-errors` for the first error and nothing beyond `-g` for
  the debugger, which clang++ and g++ both take
- `ThinComputeInterface` gives the copy of a parameter to the move version of
  `set_par()` with no `std::move()`, which prevented the copy elision;
  `Solver::get_var_value()` converts to `OFValue` the value it gives with no
  Block; `lib/makefile-c` passes the include directory of FastFlow by
  `-isystem`, and `lib/makefile-mod` gives the module interfaces also the
  include directories passed so

- a new `LagBFunction` has `intLPMaxSz` at 1, the default of
  `C05Function`, rather than at 0, which `get_int_par()` gave and
  `set_par()` refuses
- `AbstractBlock::mirror()` keeps as the size Variable of the copy the one
  that any `:Block` has been given, which the new virtual
  `Block::get_given_size_variable()` returns (nullptr in the base class,
  the multiplier lambda in `PolyhedralFunctionBlock`), rather than only
  the one of an `AbstractBlock`: the copy of a `PolyhedralFunctionBlock`
  sized by lambda took another size Variable, and sized its rows twice
- the shared library of a module and a plugin made by the makefiles record
  only the external libraries whose symbols they use, rather than all those
  of the program that defines them (with which every library of
  `tools/block_solver` needed Torch, StOpt and MPI), and have the -rpath of
  the directories -L of those libraries, so that `libSDDPBlock` loads the
  `libStOpt` it has been linked to rather than the one that the loader finds
  first (e.g., in `/usr/local/lib`)
- a library made by the makefiles is linked also against the libraries
  of its `$(<prefix>LIB)` already defined (e.g., that of the core, which
  reaches a module built alone through its libraries), which macOS and
  Windows want: `libUCBlock.dylib` had undefined symbols of the core; and
  on Windows the tool that writes the tables of the plugins runs with the
  directories of the DLLs it loads at the head of the `PATH`, there being
  no run-time path
- the shared libraries that a library made by the makefiles is linked
  against, and the tool that writes the tables of the plugins, are
  order-only prerequisites of it, and the library is linked also against
  the other libraries of the program that are there already (recording
  only those it uses, by `-dead_strip_dylibs` on macOS), so that a
  library linked again by a program in whose order of the modules it
  follows one it depends on still records it: on macOS and Windows
  `libLagrangianDualSolver`, linked again by the tests of
  `CapacitatedFacilityLocationBlock`, lost `libMILPSolver`
- an installed core (e.g., one built by a package recipe) no longer reads
  the tables of the directory of the plugins of its build tree, whose path
  it keeps, and which it read whenever it was there, stale or not: that
  directory is read only by a library of SMS++ (or by a program that a
  static one is linked into) that is in the build tree, or in the prefix of
  an installation that holds the tree, as INSTALL.sh does (so that a module
  built again there is found without installing it again), and only if no
  directory from it up to that tree or prefix is writable by anyone, the
  real paths of the file and of the tree being compared with those of the
  configuration [see `SMSpp_load_plugin()` in `SMSFactory.h`]; a directory
  of the search path writable by anyone is skipped; `PluginBuildDir_test`
  checks a core installed out of the tree and one installed as INSTALL.sh
  does

### Security

- a program of a user could load a library of another local user through
  the directory of the plugins of the build tree, which an installed core
  read: where a recipe builds in the directory of the temporary files (as
  Homebrew does, in `/private/tmp`), anyone can create that directory again
  after the build and put there a table that names a library of theirs;
  an installed core no longer reads that directory, but in the prefix that
  holds its tree, nor any directory that anyone may write in [see Fixed]

- on Windows the loader of the plugins read the tables of any directory,
  as it looked only at the permissions of POSIX to tell whether others may
  write in it: since `C:\` lets every authenticated user change what is in
  a directory that he has not made, as the `C:\smspp-project` of
  `INSTALL.ps1`, any local user could put there a table that makes the
  programs of the others load a library of his; the loader reads the owner
  and the access list of each directory [see Added]

- on Windows a directory of the tables whose access list grants to another
  user only the right to delete it (`DELETE`) was read: he could rename it
  and put at its path a directory of his, with a table that names a library
  of his; the loader now refuses it [see Fixed]

- a directory of the tables, or the map of the classes, was read where
  another user may rename it, or a directory above it, and put a directory
  of his at its path, with a table that names a library of his: under
  POSIX, through a parent that anyone may write in and that has not the
  sticky bit; on Windows, through a parent whose access list grants
  another the right to delete a child or to change the list or the owner,
  or a directory above it that grants him the right to delete it (the
  root of a file system, whose rights are the system's, is not asked). The
  loader now refuses it, telling the directory to close, by the new
  `SMSpp_dir_replaced_through()` of `SMSFactoryDir.h` asked for the
  directory and for every one above it (`PluginDirPerms_test`)

- under POSIX a directory of the tables, or the map of the classes, was
  read where its owner, or that of a directory above its real path, is
  another user than the one that runs and root, or where a group that is
  not trusted may write in it, so that the owner or the members of the
  group could put there a table that names a library of theirs; the loader
  now refuses it by `SMSpp_path_owner_untrusted()`, as the resolver does
  for its trees, the error telling the command that closes it (`chmod g-w`,
  or `chown` to the user, which root runs), and `PluginDirPerms_test`
  checks a directory open to the group of the user; the group of a
  directory above that has the sticky bit (as `/tmp`), whose members may
  not rename an entry of another, is not asked, here as for the resolver,
  and a group whose members may already become the superuser is trusted
  (the group 0 and those named `admin`, as the one of macOS that may write
  in the prefix of Homebrew, `wheel` and `sudo`)

## [0.10.0] - 2026-11-16

### Added

- `MasterProblemBlock::set_improvement_cutoff()`, with which the master
  Solver stops at the first point whose value is below the one of the
  stability centre by more than a given eps, i.e., a point that the model
  says is better than the centre, rather than prove the optimality of the
  master: `solve_master()` gives the Solver that cutoff (`dblLwCutOff`)
  before each solve and reads the point at which it has stopped (`kCutOff`)
  as a solution; only the primal master in raw form with the proximal
  stabilization or the trust region has it, and `MasterProblemBlock::
  set_int_feas_tol()`, which gives the master Solver its integrality
  tolerance [see `dblIntFeasTol` of `MILPSolver`]

- `for_each_selected()` and `has_selected()` next to
  `for_each_by_classname()`: the visit of the "meta" Configuration that
  chooses the parts of a solution by `classname()`, whose format
  `Solver::get_var_solution()` now describes once for every :Solver: a
  Block that is a key is written as the Configuration it is mapped to says
  (nullptr for all of it, sub-Blocks included), the sub-Blocks of one that
  is not are looked at in turn, and a :Solver whose solution comes in
  pieces larger than a Block writes a piece whole if any Block in it is
  chosen

- `SMSTerminate.h`, with `smspp_terminate()`, the handler of
  `std::terminate()` of the tools and the testers: it prints the type of
  the exception, demangled, and its message, or that there is no
  exception (e.g., when the destructor of a `std::thread` that can still
  be joined terminates), and aborts

- `smspp_module_exports.py` takes `--imports <module>=<macro>`, a module
  re-exported only if the macro is defined, as `--optional` does for a
  header

- the global lower bound of the primal `MasterProblemBlock`: the level row
  is the row LB <= b*d + sum_k v^k <= f_lev with any stabilization, with
  infinite sides until `set_global_LB()` and `set_f_lev()` give them, and
  `get_r()` its multiplier on the side of LB, so that the primal and the
  dual master problem are the same also with a global lower bound;
  `get_global_LB()` gives it to a Solver of the master

### Changed

- on a binary coordinate of the primal master, i.e., an integer one with box
  [ 0 , 1 ], the quadratic coefficient of the stabilization is moved into the
  linear one, since x_j^2 = x_j: with only binary coordinates the proximal
  master is a mixed-integer linear program, with the same value at every
  integer point

- `GlobalInformation::str_LocalFixingAllowed` also covers the local
  reductions that depend on the data, which are unsound as well when the
  state of a search is retained across changes of the data

- `Modification::is_of_concern()`: a physical Modification only reaches
  those who read `eModPhys`, whatever kinds it says it changes, and no longer
  those who only read the abstract representation (who see the change in the
  abstract Modification that come with it, if any); one that changes
  everything (`eModAll`, e.g., a `NBModification`) reaches anyone, and
  under `eNoBlck` a physical Modification is not issued when nobody reads
  `eModPhys` [see `Observer::issue_pmod()`]; the Block asks
  `Modification::is_of_concern_to()`, by which a `GroupModification` reaches
  whoever one of its sub-Modification reaches

- the Modification whose kind is known are issued only if someone reads
  that kind (`Observer::anyone_there_for()`, which also takes the
  Modification itself): the Function Modification passed on by
  `FRowConstraint`, `FRealObjective` and `PolyhedralFunctionBlock`, those
  that `C05SumFunction` issues for its members, the physical ones of
  `MasterProblemBlock` and the changes of its abstract representation (now
  under `eNoBlck`); `MasterProblemBlock::concerned()` also says what the
  original fathers of its easy inner Block read, since their Modification
  are passed there too

- the fictitious bound of `MasterProblemBlock::set_fictitious_LB()` is
  v^k >= 0 also when there is a finite global lower bound (with which it is
  not needed), rather than the bound minus 1; in the raw primal form it is
  F_k( x_bar ) only once that value is known, and 0 before (it used to make
  the master infeasible before the first evaluation)

### Fixed

- `MasterProblemBlock::set_box()` on a range or on a subset of the
  coordinates updates the local branching constraint, as the one on all of
  them does, when the coordinates that are binary change

- `AbstractBlock::mirror()` copied a `QuadFunction` as a `DQuadFunction`,
  losing its off-diagonal terms: the copy is a `QuadFunction`

- the `print()` of `LinearFunction`, `DQuadFunction` and `QuadFunction`
  printed the address of the field holding the `Observer` rather than the
  `Observer`

- `UpdateSolver.h` did not compile by itself, calling
  `Block::add_Modification()` with `Block` only declared, and
  `UpdateSolver::set_issueAMod()` defaulted to `eNoBlck` while the
  constructor and the field default to `eModBlck`: the header includes
  `Block.h`, and the default is `eModBlck`

- `Block::load( const std::string & )` printed an error and went on, leaving
  the Block as it was, when the file could not be opened: it throws
  `std::invalid_argument`

- `Block::is_sol_feasible()` and `Block::is_sol_optimal()` left the Solution
  they check in the Variable of the Block, the direction flag raised and the
  saved state leaked when the check threw anything other than
  `std::domain_error`: what the Block held is put back before the exception
  is passed on

- `Block::map_forward_Modification()` changed a mirror of the Block [see
  `AbstractBlock::mirror()`] with `eNoMod` whatever `issueAMod` said, so
  that a Solver of a mirror kept in sync by an `UpdateSolver` was never told
  of the changes: the mirror issues the Modification of its changes as
  `issueAMod` says

- `Block::map_forward_Modifications()` and `Block::map_back_Modifications()`
  advanced the iterator before using it, so that they skipped the first
  Modification and read past the end of the list, and took the list by
  value, so that the Modification mapped were not removed from the list of
  the caller as the comment says: they take it by reference, and ask to map
  each Modification once, in order

- `Block::register_Solver()` told the sub-Block that someone listens before
  calling `Solver::set_Block()`, so that the sub-Block that the latter had
  constructed (say, by generating the abstract representation of the Block)
  did not know it, and their Modification did not reach the Solver; it now
  tells them after `set_Block()` as well

- `LagBFunction` updated the constants of the global pool kept under
  `intPoolExtMem` == 0 after a change of the costs only if the indices of
  the Modification were still those of the Objective, and read past its end
  when Variable had been removed from it since

- `BoxSolver` bounded a ColVariable by a relaxed OneVarConstraint, which is
  not in the problem

- `C05SumFunction` merged a monotone upward change (`INFshift`) with an
  unpredictable, a downward or a negative one into a monotone upward one,
  which keeps a lower bound the change may have made invalid: they now give
  NaN, and two monotone ones stay so only if of the same sign

- `eLastFileParam` is 5, the first value of `smspp_netCDF_file_type` not
  taken by the five basic file types, rather than 4, the value of
  `eStateFile`

- the configuration, of the core and of a module that finds it, no longer
  warns that policies CMP0144, CMP0167 and CMP0169 are not set: Boost is
  found by its own package configuration file, the upper-case
  `<PACKAGE>_ROOT` are prefixes of `find_package()`, and FastFlow is fetched
  by `FetchContent_MakeAvailable()`
- the C++20 module `smspp` exports `BlockWeightMod`, `copy_group()`,
  `write_via_memory()` and the functions of the stacked solutions of
  `SMSnetCDF.h` (`write_stacked()`, `read_stacked()`, `stacked_size()` and
  the names of their dimensions, groups and variables), which the headers
  declare and `src/SMSpp.cppm` did not export

- `AbstractBlock::read_mps()` finds a row or a column by its name in a hash
  table rather than by a linear search over all the names for each entry,
  which made the read of a model quadratic in its size

- `SMSpp_classname_normalise()` no longer reads the first character of an
  empty classname, which was undefined behaviour (it aborted
  `ClassFactory_test` in a build with the assertions of the standard
  library)

- the headers compile without warnings under `-Wall`: the members of
  `ComputeConfig`, `VariableGroupMod`, `PolyhedralFunction` and
  `PolyhedralFunctionBlock` are initialized in the order they are declared,
  the index translations of `LagBFunction` compare and subtract the last
  parameters of `Solver` and of `LagBFunction` as `idx_type` rather than as
  enumerations of different types, and `MasterProblemBlock` no longer hides
  `Block::register_Solver()`; the unused parameter of the default
  `Configuration::merge_overrides()` and the result of the replacement in
  `Block::register_method()`, which only the assert reads, are marked as
  such, and the decompression of `SMSnetCDF.h` counts the change intervals
  with `std::size_t`
- the sources and the tests compile without warnings under `-Wall`: the
  unused functions, variables and lambdas are gone, the column of the MPS
  reader of `AbstractBlock` starts as `nullptr`, the loops over strings
  and pairs take them by reference, and the indentation follows the code
  in the translation of the Modification of a member of `C05SumFunction`
  and in the removal of a Range of Variable from `LagBFunction`
- `NetCDF_test` links on Windows, where the DLL of netCDF-C++ does not
  export the type objects such as `netCDF::ncDouble`

## [0.9.0] - 2026-11-03

### Added

- the getters `get_stabilization()`, `is_primal()`, `get_level()`,
  `get_zeroth_quadratic()`, `get_hard_cmp_scaling()` and `get_primal_box()`
  of `MasterProblemBlock`, which give a Solver of the master the
  stabilization, the form, the level, the quadratic 0-th component, the
  scaling of the hard components and the box of each coordinate (the
  trust region included) without access to its protected fields

- the stabilization `kNone` of `MasterProblemBlock`, i.e., the
  cutting-plane master of Kelley over the box of the Variable, which is
  that of `kTrustRegion` with an infinite radius whatever t is
  (`has_trust_region()`), in the primal and in the dual master problem,
  where z is fixed to 0 and only the finite sides of the box have a
  multiplier

- `ComputeConfig` reads a double parameter written `inf`, `+inf`, `-inf` or
  `infinity` (in any case) as `Inf< double >()` or its opposite, which the
  stream extraction of a double does not, so that a configuration file can
  give a parameter an infinite value (e.g., the radius of a trust region)

- the event type `ThinComputeInterface::eEverySolution`, called by a
  `compute()` whose result is a combination of the solutions of several
  problems it solves one after the other on the same Block (as the
  simulation of the scenarios of a policy) each time one of them has been
  written in the Block, so that whoever reads something out of each of them
  (a linearization, say) can do it while it is there, and
  `Solver::get_solution_Block()`, the Block holding that solution: the one
  of the Solver, or the copy of it on which the `compute()` solves each
  problem

- `copy_group()` and `write_via_memory()` in `SMSnetCDF.h`: the first
  copies a netCDF group into another, possibly of another file, making all
  the definitions before writing any value, so that the destination file
  leaves the define mode once; the second writes each part of a group in an
  `NcMemFile` of its own and copies all of them together, so that a file
  made of many parts is written in a time linear in its size rather than
  quadratic (in a netCDF-4 file each passage from the define mode to the data
  mode writes the metadata and flushes every dataset open in the process);
  `copy_group()` throws `std::length_error` rather than taking a file over
  the 32767 groups netCDF-C (up to 4.9.3 at least) can hold, past which it
  crashes; `NetCDF_unit_test` checks them against writing in place

- the weight of the Objective of a `Block` [see
  `Block::set_objective_weight()`] in the `Solver` and `Function` of the core:
  `LagBFunction` writes in the Objective of each Block of its inner Block the
  Lagrangian term divided by the weight of that Objective in it, its own weight
  comprised, and multiplies by the weight of the inner Block its value, the
  constant of its linearizations (those kept in the pool comprised) and its
  constant term, the Lagrangian term entering with no weight, and divides by
  it the cutoffs and the absolute accuracy it gives to the `Solver` of the
  inner Block;
  `BendersBFunction` multiplies by the weight of its inner Block, and its own,
  its value, its linearizations and its constant term; `BoxSolver` multiplies
  the coefficients and the constant of each Objective by its weight;
  `AbstractBlock::mirror()` gives the copy and its sub-Block the weights of the
  original

- the weight of the Objective of a `Block`: `set_objective_weight()`,
  `get_objective_weight()` and `get_objective_weight( ancestor )`, the
  product of the weights along the path from a `Block` up to an ancestor,
  the latter excluded, which is the factor by which a `Solver` attached to
  the ancestor multiplies the `Objective` of the `Block` (e.g., the
  probability of a scenario times the discount factor of its period); the
  weight is the optional attribute `ObjectiveWeight` of the group of the
  `Block`, read by `Block::deserialize()` and written by `serialize()`
  when it is not 1; `AbstractBlock_test` checks it, with the weights that
  are not finite and positive refused

- the weight of the Variable of a `Block`: `set_variable_weight()`,
  `get_variable_weight()` and `get_variable_weight( cblock )`, the product
  of the weights from a `Block` up to the closest one that also contains
  `cblock`, which is the factor by which a `Solver` multiplies the
  coefficients of the Variable of the `Block` in a Constraint of `cblock`
  (e.g., the number of copies of a unit in the balance of the nodes);
  `set_weight()` sets both the weights, the scaling of the whole `Block`;
  the optional attribute `VariableWeight` of the group of the `Block`;
  a change of either weight issues a `BlockWeightMod` saying which weights
  have changed, and is refused before anything changes if a `Solver`
  attached to an ancestor does not handle it
  [see `Solver::handles_weight_change()`, false by default];
  `AbstractBlock_test` checks the products, the Modification and the
  refusal

- `BranchingRule.h`, the components with which a `RelaxationSolver` can
  choose the variable to branch upon and estimate the children of a
  branching, knowing nothing of the enumerative Solver that uses it nor of
  the relaxation: `BranchCandidate`, a candidate described by its values in
  the point of the candidates and in a second point, its block, its
  position and its cost (the variable being known to the RelaxationSolver
  only, by an index), `BranchingFeatures`, its fractionality and its eight
  features, `StrongBranching`, the product score out of the bounds of the
  two children that the RelaxationSolver computes, with the CSV of its
  data, `LearnedBranching`, a perceptron on the features read from a file,
  `BranchEstimator`, the interface of a RelaxationSolver that estimates the
  best value under each child, `PseudoCosts`, the pseudocosts of the
  candidates and the estimates of the children of Benichou et al. (1971),
  and `LearnedPseudoCosts`, the priors of the pseudocosts read from a file
  of two `LearnedBranching` models; `BranchingRule_unit_test` checks them

- `cmake/smspp_module_exports.py --update <interfaces>` writes the
  interface of a C++20 module again from itself, which says how it was made
  (the name, the modules it imports, the optional and the excluded
  headers), with the flags read from the `compile_commands.json` given by
  `--compdb`; with `--check` it prints the differences instead, and fails
  if there are any, which the nightly job of the modules of the umbrella
  does after building them

- the job `makefiles` of the pipeline builds the core with its makefiles,
  with g++ and then with clang++ and the C++20 module, and runs
  `Module_test` [see `ci/makefile` of the umbrella]

- `cmake/FastFlow.cmake`, installed and included by the package
  configuration file: `smspp_fetch_fastflow()` fetches FastFlow once, with
  the MSVC patch, for the core and for a module built alone, which an
  installed core does not give it

- `SMSppCLANG`, `SMSppSWERR` and `SMSppSWDBG` in `lib/makefile-OS`: whether
  `$(CC)` is clang++, asked when first needed, and the options that stop at
  the first error and give the debugging information, which clang++ and g++
  spell differently; the makefiles of the tests and of the tools take them,
  and build also with g++

- `lib/makefile-mod`, the makefile of the C++20 modules: with `SMSppMOD`
  not empty (e.g., `make SMSppMOD=1`) and clang++ 16 or later, the makefile
  of the core and those of the modules compile their interface into a
  module file, all of them in `obj/` of the core, and into an object that
  goes with the other ones; `SMSppMODrule` and `SMSppMODlib` are the rules
  that the makefile of a module expands with one line, and
  `test/makefile-Module` builds the test that imports `smspp`

- `cmake/CheckModule.cmake`, installed with the package configuration file,
  which includes it: `smspp_check_module()` turns `SMSpp_BUILD_MODULE` off
  in the calling directory, with a warning that says why, when the C++20
  module cannot be built (a CMake older than 3.28, a generator other than
  Ninja 1.11 or Visual Studio, a compiler other than Clang 16 with
  `clang-scan-deps` or MSVC 19.34 or later, or a module it imports that is
  not there); the core and every module call it before building their
  module

- `Modification::set_changes()`, which whoever forwards a Modification and
  knows more of what it does than the one that issued it uses to say so: an
  `FRowConstraint` and an `FRealObjective` say what the `shift()` of their
  Function does before passing a `FunctionMod` on to the Block. Shifted
  upwards, the region of an `FRowConstraint` may shrink if its RHS is finite
  and grow if its LHS is, downwards the opposite, with only `eModCnsCoef` and
  no effect while it is relaxed; the objective of an `FRealObjective` moves
  the way of the shift, with only `eModObj`. Hence a `LagBFunction` keeps its
  pool when the Function of a Constraint with RHS at +INF is shifted upwards,
  and a Solver that reads only the Objective no longer receives the
  `FunctionMod` of a Constraint, nor one reading the Constraint that of the
  Objective

- `AbstractBlock::mirror()` keeps the size Variable of the mirrored Block:
  the copy owns the copy of one the Block owns, and keeps one an
  `AbstractBlock` had been given, whose rows it has already sized, taking no
  other one in either case; a copy of an unsized Block can still be given one
  of its own, which need not be the one of another copy of the same Block

- `Solver::set_excluded_objectives()`, `get_excluded_objectives()` and
  `is_objective_excluded()`: the Block whose Objective a Solver must ignore,
  their Variable and Constraint being loaded, next to the sub-Block it must
  ignore altogether [see `set_excluded_blocks()`]

- `MasterProblemBlock::set_hosted_Block()`: the primal master hosts a Block
  as a sub-Block it does not own, so that its Solver has all the Constraint of
  the Block, of any type, and gets their Modification through the usual
  channel; the rows x_j - d_j = x_bar_j (x_j - d_j = 0 in raw form) bind the
  coordinates of the Block to the Variable of the master, the sides following
  the stability centre, so that the feasible set is the projection of the one
  of the Block. The Objective and the sub-Block of the hosted Block are given
  to the Solver of the master to be ignored, and the multipliers of the rows
  enter the aggregate as those of the linear constraints do

- `MasterProblemBlock::set_linear_constraints()`: the linear constraints l <=
  A x <= u on the variables of the master problem, which the primal master
  has as rows on its Variable, with the sides following the stability centre
  in the displacement form; their multipliers are part of z* = - d* / t, and
  hence of the aggregated linearization error, and under the trust region
  they are balanced against the box as the rows of the easy
  `BendersBFunction` are. With them `solve_master()` solves the master even
  when every bundle is empty, the step having to satisfy them, and the caller
  gives the empty components their fictitious bound. The dual master has
  their multipliers, as it has those of the box: two non-negative Variable
  per row in the coupling rows, with the sides in the objective; setting them
  again replaces the old ones, whose multipliers leave the dual master.
  `remove_vars()` refuses to remove a coordinate that is in one of them

- the methods factory has families that take two values per Index, each in
  a span of its own, for the setters (`MS_sp_dbl2_rngd` and
  `MS_sp_dbl2_sbst`) and for the queries (`MS_qry_dbl2_rngd` and
  `MS_qry_dbl2_sbst`), which lets a Block whose items have two parameters of
  the same kind

- the methods factory has families for a parameter that is a single scalar,
  or a pair of scalars, with no slice: the setters `MS_dbl` and `MS_dbl2`,
  ( double [ , double ] , ModParam , ModParam ), and the queries
  `MS_qry_dbl` and `MS_qry_dbl2`, writing into ( double & [ , double & ] ),
  say for the size of a unit, which has no Index to give

- `Constraint::clear()` and `ColVariable::is_feasible()` of any container
  of the items, of any container of containers of them and of a
  `boost::multi_array` of containers of them (e.g., a `std::deque`, a
  `std::deque` of `std::vector`, a `boost::multi_array` of `std::deque`),
  like `RowConstraint::is_feasible()` already did, next to the specific
  overloads for the containers of the groups of a Block, which are kept

- `NcMemFile` (in `SMSnetCDF.h`), a `netCDF::NcFile` held in memory, created
  empty or opened read-only on the bytes of a netCDF-4 file, whose `close(
  Image & )` gives those bytes (netCDF-C 4.6.2 or later);
  `Block::serialize( std::vector< unsigned char > & , int )` and
  `Block::deserialize( std::span< const unsigned char > , unsigned int ,
  Block * )`, which write a Block to such an image and read it back, e.g.,
  to copy a Block as it is now, its changes included, without passing
  through the filesystem

- the C++20 module `smspp` (`src/SMSpp.cppm`), which exports every name
  that the headers declare at namespace scope, so that a source file can
  write `import smspp;` in place of the `#include` of the headers; it is
  built with the CMake option `SMSpp_BUILD_MODULE` (CMake 3.28, Ninja, Clang
  16 or later) as the target `SMS++::SMS++_module`, and
  `cmake/smspp_module_exports.py` writes it from the AST of the headers, as
  it writes the module of any other SMS++ module (which re-exports those it
  depends on, with the names of an optional library inside an `#if` and the
  headers of another library left out)

- `write_stacked()`, `stacked_size()` and `read_stacked()` in `SMSnetCDF.h`:
  the first writes the parts of a group in one sub-group, stacking those
  whose netCDF trees are identical along a dimension `Stacked` in front of
  each of their variables (one stack per tree, with the index of where each
  part is, if they differ), so that the file has the groups of one part of
  each tree however many the parts (a netCDF file holds at most 32767
  groups); the last gives back one part in an in-memory file, the stacks
  nested in it included

### Changed

- the `register_method()` taking a member function of a `:Block` (or a const
  one, for a query) no longer deduces the parameter types from it, which are
  those given or those of the `arg_packer_helper`, so that a member function
  that is not overloaded can be registered too (GCC refused to deduce the
  pack of a member function with `ModParam` after it)

- the methods factory takes the data of a setter only as a span:
  `DataMapping::set_data()` takes a `std::span< const double >` of the data
  in place of an iterator into them, and `SimpleDataMapping` gives the
  function it calls a `std::span< const DataType >` of the data its SetFrom
  selects (its `F` is a `FunctionType` of that span), throwing
  `std::invalid_argument` if SetFrom goes past the end of the data;
  `BendersBFunction::modify_constants()` takes a `MF_dbl_sp`, and throws
  `std::invalid_argument` if it is shorter than the Range or the Subset, and
  is registered in the methods factory in that form; `Misc_unit_test` checks
  a SetFrom going past the end of a span

- the README leaves the channels that distribute SMS++ to the
  installation guide of the wiki (Installing-SMS++), keeping the names
  of the packages of the module

- a weight of the Objective or of the Variable of a Block may be 0 (a
  Block that counts for nothing, say, a unit of which there is no copy):
  the weights are finite and not negative, and `LagBFunction` gives the
  Solver of an inner Block of weight 0 no cutoff nor accuracy, which it
  would otherwise divide by the weight

- a change of the weights of a `Block` asks the `Solver` of its ancestors
  up to the first one that is a `Function` (the `LagBFunction` or the
  `BendersBFunction` whose inner `Block` it is in), which tells those above
  it of the change as a change of itself; `LagBFunction` takes a
  `BlockWeightMod` from its inner `Block`, computes the weights of its
  `Objective` again, writes the Lagrangian costs again with them and
  issues an `AlphaChanged` `LagBFunctionMod`; `LagBFunction_unit_test`
  checks it with a `Solver` above the `LagBFunction` that does not handle
  a change of the weights

- the documentation of `NcMemFile` says that the root group of an image
  opened again gives its groups and its variables in the order of their
  names, netCDF-C not tracking the order of creation in the root of a file
  in memory, while the other groups keep it

- `SMSpp_BUILD_MODULE` is ON by default where the C++20 modules can be built
  and the compiler is Clang, and OFF elsewhere (MSVC included, where they are
  built on request): `cmake/CheckModule.cmake` decides it when it is first
  included, if the option is not given, and then turns off a module that
  cannot be built with a status message, keeping the warning for an `ON`
  that was asked for; the makefiles build the modules only on request, as
  before

- the global module fragment of an interface written by
  `cmake/smspp_module_exports.py` includes only the headers that no other
  header of the module includes, e.g., 15 of the 52 of the core in
  `src/SMSpp.cppm`, while the names are read from all of them as before

- what a Modification changes is a field of `Modification`, which the
  constructor takes and `changes()`, no longer virtual, returns: a derived
  class passes its value to the constructor of its base, or sets it in its
  own with `set_changes()`, instead of overriding `changes()`, and a
  `GroupModification` keeps the or of its sub-Modification as they are
  added, and gets that of a GroupModification nested in it when the channel
  of the latter is closed (`Block::close_channel()`)

- `SMSppMODrule` of `lib/makefile-mod` takes the prefixes of the modules
  that a module imports (e.g., `MILPS BAXSLV`) in place of their module
  files, and compiles the interface with the `*INC` of those modules and
  of the ones they import, so that it finds the headers of its
  dependencies also when the basic makefile of the module is included

- `SMSpp_BUILD_MODULE` no longer stops the configuration when the C++20
  module cannot be built: it is turned off with a warning, and the build
  goes on with the headers; with GCC the module is not built, since GCC (up
  to 15 at least) refuses the entities of internal linkage (e.g.,
  `Eigen::Dynamic`) that the headers of Eigen and Boost expose to the
  templates of a module

- `SMSTypedefs.h` keeps the type definitions and includes three new headers
  with the rest of what it held, moved there unchanged: `SMSFactory.h`, the
  macros that insert a class in its factory; `SMSStreams.h`, the
  `operator<<()`, `operator>>()` and `eatcomments` of pairs, containers and
  `boost::multi_array`; `SMSnetCDF.h`, the functions that serialize and
  deserialize to/from netCDF groups, and `NcMemFile`. Including
  `SMSTypedefs.h` gives all of them as before

- `MasterProblemBlock::CreateEmptyMP()` reads bit 3 (+8) of `DoEasyCmp` as
  `use_easy_size_variables( false )` and bit 4 (+16) as
  `use_easy_mirrors( true )`, as `intDoEasy` of BundleSolver now does
  (formerly bits 4 and 5)

- the functions of `BlockInspection.h` and `Inf()` of `SMSTypedefs.h` are
  `inline` instead of `static`, so that each translation unit no longer gets
  a copy of its own and a module can export them

### Removed

- the iterator forms of the methods factory: `Block::MF_dbl_it` and
  `Block::MF_int_it`, the parameter type lists `MS_dbl_rngd`, `MS_int_rngd`,
  `MS_dbl_sbst` and `MS_int_sbst`, the maps `MF_dbl_rngd_map`,
  `MF_int_rngd_map`, `MF_dbl_sbst_map` and `MF_int_sbst_map` and the
  factories that held them; a setter with data is registered with
  `MF_dbl_sp` or `MF_int_sp`, i.e., with the lists `MS_sp_D_S`

- the bytecode of `cmake/smspp_module_exports.py`, which had been
  committed by mistake; `__pycache__/` is ignored

- `RelaxationSolver::classify()` and its `mod_effect`: what a Modification
  does to the problem is said by the Modification itself
  [see `Modification::changes()`], which an enumerative Solver can read
  without asking the RelaxationSolver

### Fixed

- `SimpleDataMapping::set_data()` with an empty SetFrom and a SetTo that is
  not empty broadcast no value over SetTo dividing by zero; with an empty
  SetFrom it now does nothing

- `Constraint::clear()` and `ColVariable::is_feasible()` of a `std::list`
  no longer fail to compile with MSVC, which found the call ambiguous
  between the overload for `std::list` and the one for any container: the
  overloads for `std::vector` and `std::list`, which did what the generic
  ones do, are gone, and the generic ones, as those of
  `RowConstraint::is_feasible()`, take the container with all its template
  arguments (e.g., the allocator)

- on Windows, the executables that copy their DLLs next to themselves
  are linked one at a time (a job pool of Ninja), since two copies of the
  same DLL into one directory collided (e.g., with the clang++ of MSYS2)

- `Observer.h` and `Solver.h` include `<atomic>`, whose `std::atomic_flag`
  they use, instead of finding it through other headers: the libc++ of
  MSYS2 does not include it on their behalf

- the version of a library found by `cmake/FindEigen3.cmake`,
  `cmake/FindnetCDF.cmake` or `cmake/FindnetCDFCxx.cmake` is kept in the
  cache, with the include directory it is read from, and read again when that
  directory changes: a configure that took the paths from the cache left
  `Eigen3_VERSION`, `netCDF_VERSION` and `netCDFCxx_VERSION` empty

- `cmake/FindEigen3.cmake`, `cmake/FindnetCDF.cmake` and
  `cmake/FindnetCDFCxx.cmake` drop the cached paths of a library when one of
  them does not exist any more (e.g., in a build directory configured once
  outside and once inside a container, or after an upgrade), so that all of
  them are searched again; the stale include directory was kept, since
  `find_path()` does not search a cached one again, and the configuration
  stopped on reading the version from a header that is not there

- `cmake/FindnetCDF.cmake` quotes the properties of `netCDF::netcdf`: with an
  `HDF5_LIBRARIES` of more than one library (as the HDF5 of Debian and Ubuntu
  gives) `set_target_properties()` stopped the configuration with an
  incorrect number of arguments

- `BlockSolverConfig::apply()` deletes the `Solver` it has created when
  its `ComputeConfig` does not apply (e.g., a parameter the `Solver` does
  not know), which was lost

- `FRealObjective` and `FRowConstraint` do not ask their `Block` whether
  to issue the `Modification` of a new `Function` when told `eNoMod`, as
  their destructors do: an `Objective` or a `Constraint` that a `Block`
  does not own, deleted after the `Block` by whoever made it, read the
  `Block` that was gone

- `MetaBlockConfig::set_map()` and `MetaBlockSolverConfig::set_map()`,
  refusing an entry of the wrong type, wrote its name in the message after
  deleting the map that held it

- a mirror `AbstractBlock` forgets the dynamic `ColVariable` that the
  original removes, which it keeps refusing: `set_size_variable()` then
  read the removed one

- `Block::new_Block()`, `Change::new_Change()`,
  `Configuration::new_Configuration()`, `Solution::new_Solution()`,
  `State::new_State()` and `SimpleDataMappingFactory::deserialize()` delete
  the object they made when its `deserialize()` throws, which was lost

- `SimpleDataMapping::serialize()` writes the name of its method by the
  `serialize()` of a `std::string`, which hands netCDF the `char *` it
  wants, instead of the generic one, which handed it the `std::string`
  itself: with the libc++ of macOS the write crashed

- `LagBFunction::set_default_inner_BlockConfig()` deletes the
  `OCRBlockConfig` it applies, which was lost

- the target of the core links the threads (`Threads::Threads`, and
  `find_dependency(Threads)` in its configuration), which the core and
  FastFlow use and which are not in the C library everywhere: with the
  clang++ of MSYS2 the DLL of a module that includes FastFlow did not link

- the factories of `Change`, `Solution` and `State` are defined in the
  source files instead of the headers, so that there is one of each also
  when the libraries are DLLs of Windows, each of which had a copy of its
  own: a `Solution` registered in the DLL of a module was not found by the
  core (e.g., with the compilers of MSYS2)

- `MasterProblemBlock::set_zeroth_quadratic()` and `CreatePrimalMP()` throw
  `std::logic_error` when the quadratic 0-th component meets a stabilization
  that is not the proximal one, as its documentation said: with the trust
  region it was accepted, and the bundle then expected a decrease that the
  function did not give, stopping by noise reduction with the radius at
  its maximum

- `MasterProblemBlock::get_conjugate_stabilization()` is 0 at z = 0 under
  the trust region also when t is infinite, rather than the NaN of an
  infinite t times a zero norm

- the documentation of `MasterProblemBlock::stabilization_type` says that
  `CreateDualMP()` builds the trust region too

- `strLogFileName` of `Solver` is kept, and `get_str_par()` returns it: a
  `ComputeConfig` applied again, or the one restoring the previous
  parameters, opened the file again and emptied it, and the empty name put
  a file that is not open as log in place of the one given with `set_log()`

- the constant of a linearization of `LagBFunction`, the last one and those
  stored in the global pool, is taken from the bound of the inner Solver
  (the epigraphic one of a convexified primal) only when that bound is the
  value of the function: an inner Solver stopped at a cutoff with a primal
  solution put the linearization through its bound, below a concave function
  (above a convex one), which cut its optimum off and made a Lagrangian dual
  stop below it; `LagBFunction_unit_test` checks it with an inner Solver
  stopped at a cutoff

- the constructor of `C05FunctionModLin` checks that the `Variable` and the
  changes are as many: it compared the sizes of its arguments after moving
  them into the fields, so that the check never failed

- the names of the parameters of the inner Solver that a `LagBFunction`
  gives: `[int|dbl|...]_par_str2idx()` shifted the index of the inner
  Solver the way that leads from the `LagBFunction` to it, and
  `[int|dbl|...]_par_idx2str()` the other way round (the vector-of-int one
  with the shift of the double parameters), so that a parameter of the
  inner Solver that is not one of `Solver` (e.g., `intPDSol` of the
  `BoxSolver`, 6 there and 11 in the `LagBFunction`) was named by the index
  of another one, and a `ComputeConfig` of the `LagBFunction` setting it by
  name set that other parameter (`intNoSol`); `LagBFunction_unit_test`
  checks the names both ways

- `BendersBFunction::get_linearization_coefficients()` with a
  `SparseVector` and a `Subset` gave the coefficients with the opposite sign
  of those of the other three forms; the unit test compares the four forms

- `expected_dims()` and `expected_vars()` of `Block`, `AbstractBlock`,
  `PolyhedralFunctionBlock`, `PolyhedralFunction` and `AbstractPath` are
  declared also with `NDEBUG`, which only turns off the check of
  `Block::deserialize()` that calls them: `NDEBUG` changed the virtual
  table of `Block`, so that an object compiled with it linked with one
  compiled without called the wrong virtual method (e.g., a
  `BlockSolverConfig` attached no Solver)

- `src/SMSpp.cppm` exports `C05SumFunction`, which it did not since the
  header was added after the interface was written

- `cmake/smspp_module_exports.py` writes the translation unit that it
  compiles in a directory of its own, since an `#include "..."` is looked
  for first in the directory of the file that has it, and a header with the
  name of one of the module left in the temporary directory was taken in its
  place; it no longer writes an empty namespace, where the only names were
  classes declared in advance, which made the interface of MILPSolver depend
  on the backends of the build

- `AbstractBlock` no longer leaks the `Objective` it makes in `read_lp()`,
  `read_mps()` and `mirror()`, which it now deletes in its destructor and
  when a model is read over another, nor the two lists of the size
  `Variable` of `set_size_variable()`, nor the containers of a model read
  over another one: `reset_static_constraints()` and
  `reset_static_variables()` of `Block` take `dispose`, false by default,
  which deletes the containers the `Block` owns too

- `AbstractBlock::read_lp()` reads the power of a quadratic term with blanks
  around its `^`, as in `x ^2` (the form written by Gurobi, which it refused
  saying that `""` cannot be the name of a column), `x ^ 2` and `x^ 2`

- `NcMemFile` no longer lets HDF5 print an error for each attribute
  that netCDF looks for and does not find when an image is read in a thread
  other than the first one using netCDF (the copies of an `SDDPBlock` in
  the threads of an `InvestmentFunction` printed hundreds of them): netCDF
  turns the printing off only in its first thread, while a thread-safe
  HDF5 keeps it per thread. HDF5 is an optional dependency, found by
  CMake, and without it nothing changes but the log

- the documentation of `C05Function.h`, `BendersBFunction.h`,
  `MasterProblemBlock.h` and `QuadFunction.h`: a `\f(` written for f( and
  the TeX quotes `` ``x'' `` opened a formula or a code span that Doxygen
  never closed, so that it dropped the rest of the file (the class
  `C05Function` was missing from the reference) or put the comments in
  the types of the methods

- `AbstractBlock::read_lp()` gives a column fixed in the Bounds section
  (`x = v`, or equal lower and upper bounds) the value v: it was fixed at
  the default value 0, and a MILPSolver took 0 as both its bounds

- `LagBFunction::set_inner_block()` throws, naming the class of the Block,
  when a Block of the inner Block has an Objective that is neither linear
  nor quadratic, e.g., a `PolyhedralFunctionBlock` in its natural
  representation, which it used to read as a `LinearFunction`, with a
  segmentation fault
- `MasterProblemBlock`: the rows of an easy `BendersBFunction` absorbed in
  the primal master keep their sides b_i in the iterate form, where the
  Variable is x, rather than moving them to A_i x_bar + b_i as in the
  displacement form, and a change of the stability centre now issues the
  Modification of the sides, which a Solver attached to the master did not
  see

- `Block::remove_dynamic_constraints()` and `remove_dynamic_variables()`
  taking iterators, and `remove_dynamic_constraint()` /
  `remove_dynamic_variable()`, check the iterators before changing anything
  when the Modification is issued: unordered ones, or one not in the list,
  throw `std::invalid_argument` with the list, its items and what they are
  active in left as they were, rather than half-spliced

- `AbstractBlock::write_lp()` writes the constant term of the Objective and
  of the rows, which it left out: the constant of the Objective was lost in
  every netCDF round trip of an AbstractBlock, and a row with a constant
  term was read back as a different row

- `PolyhedralFunction::serialize()` writes the columns of A also when the
  function has no active Variable yet, e.g., in a PolyhedralFunctionBlock
  just deserialized, which was written back with no column and so lost A

- `Block::serialize( std::string , int , false )` throws if the file is there
  and cannot be opened for appending, leaving it as it was, rather than
  writing a new file over it; a file that is not there is still created

- `Configuration::serialize( std::string , int , false )`, likewise, throws
  if the file is there and cannot be opened for appending, rather than
  writing a new file over it

- `AbstractBlock::write_mps()` writes the constant term of the Objective, as
  minus the right-hand side of the objective row (as the solvers write it),
  and moves that of a row to its sides; `read_mps()` reads the right-hand
  side of the objective row, which it refused, as the constant term of the
  Objective

## [0.8.0] - 2026-10-09

### Added

- the inner Block of an easy component that has taken lambda of a
  `MasterProblemBlock` as its size Variable belongs to that master only:
  the master of another Solver does not give it its own lambda, and throws
  if it finds it sized by another master, since the column of one master
  cannot be in the rows that another one solves

- `MasterProblemBlock::aggregate_mass()`, the mass the aggregate of the
  dual master is divided by: lambda + r, i.e., that of the rows of the
  components and of the global lower bound row, or that of the level row in
  the pure level form

- in the dual `MasterProblemBlock` an easy component whose inner Block owns
  no size Variable is given lambda by `Block::set_size_variable()`, and is
  scaled by it if the Block takes it; if it does not, and
  `MasterProblemBlock::use_easy_mirrors( true )` (bit 5, +32, of the
  `DoEasyCmp` of `CreateEmptyMP()`) asks for it, the master puts in its
  place a copy of it (`AbstractBlock::mirror()`) sized by lambda, writes in
  the copy the Modification of the inner Block, and the solutions of the
  copy back into it, and puts the inner Block back, unscaled, if one of its
  Modification is one the copy cannot follow. lambda is free, and with it
  the global lower bound enters the master, when every easy component is
  scaled in one of the three ways, and fixed to 1 otherwise, as by
  default for an inner Block that neither owns nor takes a size Variable.
  `MasterProblemBlock::use_easy_size_variables( false )`, i.e., bit 4 (+16)
  of the `DoEasyCmp` of `CreateEmptyMP()`, fixes lambda to 1 and neither
  gives lambda to an inner Block nor makes copies, for the cheaper master
  without it

- `AbstractBlock::set_size_variable()`: a mirror takes a size Variable v and
  writes into itself the mirrored Block scaled by v, every row
  l <= a x <= u being l v <= a x <= u v (with a second row for a ranged
  one), the finite nonzero sides of the OneVarConstraint (whose copy keeps
  its sides 0, or is moved onto a ColVariable of its own), the bounds
  -1 / 1 of the unitary ColVariable and the value of a fixed ColVariable
  being rows, and the constant of the Objective the term
  of v; nullptr takes it away. An AbstractBlock that is not a mirror does
  not take one, its setters comparing a new value with the current one,
  which would be the scaled one; `Block::set_size_variable( nullptr )` is
  documented as taking back the Variable given, if the Block can.
  `AbstractBlock::mirror_write_duals()` writes the dual values of the copy
  into the mirrored Block

- `AbstractBlock_test` checks the sized mirror
  (`AbstractBlock::set_size_variable()`): feasibility of the scaled points,
  the rows, bounds, unitary and fixed ColVariable and the constant of the
  Objective written with the size Variable, the changes of the original
  followed, dynamic Constraint and ColVariable added and removed, the duals
  written back, and the copy unsized again

- `Block::set_owned_size_variable()`, which declares a Variable that the
  Block has created, and with which it has written its Constraint, as the
  column of its size parameter; the base `get_size_variable()` returns it

- the ModConcern tells the integrality of the Variable (`eModVarType`,
  `changes_integrality()`) from their other data (`eModVarData`: fixing,
  bounds, sign), so that the Solver of a continuous relaxation can leave the
  former out of what it reads; what a change of the state of a Variable
  means is said by the Variable itself (`Variable::state_changes()`), and
  `ColVariable` tells which of its bits is the integrality

- the ModConcern tells the sides of the Constraint (`eModCnsSide`, relaxing
  and enforcing included) from their coefficients (`eModCnsCoef`), since a
  dual solution stays feasible when only the former change
  (`changes_only_sides()`), and a physical Modification may also say what it
  changes in terms of the model; `BendersBFunction` keeps its global pool
  when only the sides of Constraint it does not handle change, the
  constants of its linearizations being computed again (`AlphaChanged`,
  `sides_changed()`), instead of sending the "nuclear" Modification

- `MasterProblemBlock` implements the trust region (`kTrustRegion`) in the
  dual MP too: the box of the multipliers s^+ / s^- is the box [ L , U ]
  intersected with { x : || x - x_bar ||_inf <= t }, Var_z is fixed to 0,
  and the MP is linear; z* is the part of the multipliers that belongs to
  the trust region, and d* the dual value of the coupling rows. In the
  primal MP z* is read from the dual values of the rows, the cuts and the
  absorbed rows of a `BendersBFunction`, rather than from the reduced costs
  of the Variable. `get_conjugate_stabilization( t )` returns D*_t( z* ),
  i.e., t || z* ||_1 under the trust region and ( t / 2 ) || z* ||_2^2
  otherwise; under the trust region the predicted decrease of the dual MP is
  - ( Sigma* + t || z* ||_1 ), that of a component < z*_k , d* > - Sigma*_k,
  and the slope given by `sensitivity_analysis()` - || z* ||_1

- the return code `kCutOff` of `Solver`, placed after `kStopIter` and hence
  in [ `kOK` , `kError` ): the Solver stopped because the cutoff given by
  `dblUpCutOff` or `dblLwCutOff` was reached, so it has something to
  report but not a certified optimal solution

- `AbstractChange`, a Change of the abstract representation of a Block (the
  objective coefficient, the integrality, the fixing and the bounds of a
  ColVariable, the sense of an Objective), each element identified by an
  AbstractPath; fixing a ColVariable that is fixed at another value unfixes
  it first, so that the Block is told of both steps

- the event `eColumnPurged` of `LagBFunction`, whose handlers are called
  before a Solution of the global pool that is no longer feasible for the
  inner Block is deleted, and may take it with
  `release_current_purged_solution()`; `restore_purged_solutions()` puts
  them back, telling the Observer with one Modification of type
  `GlobalPoolAdded`

- `Modification::is_physical()`, `may_shrink_region()` and the other readers
  of a ModConcern are also methods of the Modification itself (e.g.,
  `mod->is_physical()`), which read `changes()`; `LagBFunction` decides
  through them what to do with a Modification of the inner Block it does
  not recognise, which it used to ignore: one that may shrink the feasible
  region has the global pool checked, an abstract one that changes the
  Objective is reported as unknown, any other is ignored

- `Solution::adapt()` adapts a Solution to a Modification of its Block, and
  answers whether it is unchanged, adapted or no longer valid: it drops the
  values of the removed dynamic Variable or Constraint it holds values of
  (`drop_dynamic_values()`) and of what a physical Modification it reads
  removes (`drop_physical_values()`), a `NModification` invalidates it and a
  `GroupModification` is adapted to one sub-Modification at a time;
  `Solution::adapts()` says the kinds whose elements a Solution holds values
  of (`ColVariableSolution` the Variable, `RowConstraintSolution` the
  Constraint, `ColRowSolution` both, the base class anything). The global
  pools of `LagBFunction` and of `BendersBFunction` call it

- `Solver::concerned_by()` says the kinds of Modification a Solver reads
  (all of them in the base class), and a Block passes its Solver only those
  of a kind they read (`Modification::is_of_concern()`);
  `Block::concerned_by()` says those the Block reads itself (none in the
  base class), `Observer::concerned()` the kinds read by anyone listening
  (for a Block, the "or" over its Solver and its ancestors), and
  `anyone_there_for()`, `issue_mod()` and `issue_pmod()` with a kind tell
  whether a Modification of that kind has to be issued at all

- `Modification::changes()` says what a Modification changes and what effect
  it may have on the problem, as a `ModConcern` bit mask: the kind
  (`eModPhys`, the data or the set of the Variable, `eModVarData` and
  `eModVarSet`, the data or the set of the Constraint, `eModCnsData` and
  `eModCnsSet`, and the Objective, `eModObj`) and the possible effects
  (`eRegnShrink`, `eRegnGrow`, `eObjUp`, `eObjDown`), read through static
  methods (`is_physical()`, `lower_bound_stays_valid()`, ...); a physical
  Modification says "any effect", an abstract one "anything abstract, any
  effect", and `VariableMod`, `ConstraintMod`, `ObjectiveMod`, `BlockModAD`,
  `FunctionModVars`, `NModification` and `GroupModification` say what they
  know. `Modification_test` checks them

- with t = infinity and no finite level, the primal master of the pure level
  that `restore_initial_level_objective()` gives back is the cutting-plane
  one, whose value is a lower bound, which the level variant of the integer
  method of `BundleSolver` uses

- `MasterProblemBlock::set_local_branching( kappa )` gives the binary
  coordinates of the primal master in raw form, i.e., the integer ones with
  box [ 0 , 1 ], the local branching constraint Delta( x , x_bar ) <= kappa
  of the stabilized Benders' method of Baena, Castro and Frangioni (Manag.
  Sci. 66, 2020), which follows the stability centre, and the trust region
  then acts on the other coordinates only; `add_reverse_local_branching()`
  excludes the current region with Delta( x , x_bar ) >= kappa + 1, a
  constraint that stays when the centre moves, and
  `clear_reverse_local_branching()` removes them all. `remove_vars()` drops
  them all as well, and writes again the one around the centre

- `MetaBlockSolverConfig` and `MetaBlockConfig`: a BlockSolverConfig and a
  BlockConfig that, besides configuring the Block they are applied to with
  their own fields, carry a map from `classname()` to the
  BlockSolverConfig / BlockConfig of the descendants of that Block, `"*"`
  being that of the classnames not in the map. The map is a
  `SimpleConfiguration< std::map< std::string , Configuration * > >`,
  written after the usual fields (or as `*filename`); clearing the
  `MetaBlockSolverConfig` clears those of the map too, so that it removes
  all the Solver it has registered

- `for_each_by_classname()`, which dispatches such a map over a tree of
  Block, father-first, looking up the sub-Block of a Block only after it
  has been configured, since configuring it may change them

- `LagBFunction::set_lazy_inner_BlockSolverConfig()`: a BlockSolverConfig
  for the inner Block that the LagBFunction applies, in additive mode, the
  first time it is computed, so that an inner Block that is never computed
  (say, an easy component of a BundleSolver) gets no Solver;
  `lazy_inner_BlockSolverConfig_pending()` tells whether that has happened

- `LagBFunction::intInnrSlvr` set to -1 means that the LagBFunction has no
  inner Solver, whatever Solver its inner Block has: `compute()` then
  throws, rather than returning `kError` as it does when the inner Block
  has no Solver at all, until a BlockSolverConfig that the LagBFunction
  applies itself (that of `set_ComputeConfig()` or the lazy one) registers
  some, the first of which then becomes the inner Solver

- `MasterProblemBlock::add_easy_coupling( easy_id , j , local_i )`, the
  reverse of `drop_easy_coupling()`: the easy component gets the terms of
  its Lagrangian term on the coordinate j, already in the master, in the
  coupling row of j, those left at 0 by a previous drop getting their
  coefficient back, and in the displacement form the x_bar_j part in the
  Objective coefficients of the same Variable. The positions of these
  Objective corrections are kept one per Variable, since a Variable with
  no correction yet gets its term after those of the coordinates

- `MasterProblemBlock::add_vars( n , coefficients )` takes the master problem
  from its coordinates to those plus `n` without building it anew, so that
  the stability centre, t, the level and the references stay where they
  are. The Variable and Constraint that exist once per coordinate (`Var_d`
  and `Bounds_d` in the primal form, `Var_z`, `Var_s_plus` and
  `Var_s_minus` in the dual one) are dynamic groups kept in `std::list`,
  each with a parallel `std::vector` of pointers for the access by index;
  `add_vars()` appends the new coordinates to them, together with their
  coupling rows (dual form), their terms in the level row (primal form) and
  in the Objective, whose positions are kept one per coordinate, and gives
  each hard component the new columns of its matrix, which `coefficients`
  carries indexed by the bundle slot of each cut. A coordinate is born at
  zero in the stability centre as in the point of every cut, hence no
  constant moves and no linearization error changes. Everything travels in
  one channel, so the Solver of the master updates the problem in place.
  `MasterProblemBlock::remove_vars( subset , sz )` does the converse: it
  projects the cuts of the hard components on the remaining coordinates,
  removes the Variable, Constraint and terms of the removed ones and
  compacts the per-coordinate state, again without building the master
  anew

- `LagBFunction` has the string parameter `strChkCfg`, the name of the file
  of the Configuration passed to `is_sol_feasible()` of the inner Block when
  an entry of the global pool is checked (typically, the tolerance of the
  check); empty, the default, leaves the one of the BlockConfig of the
  inner Block

- `MasterProblemBlock::set_integer()` declares which coordinates of the
  primal master in raw form are integer, so that its Solver solves a
  mixed-integer problem, and `solve_master()` does not ask such a master for
  the dual solution it does not have; `get_master_bound()` gives the lower
  bound on the optimal value of the last master, which is less than its
  value when a mixed-integer master stops at a relative gap

- the trust region `kTrustRegion` in the primal `MasterProblemBlock`: the
  master has the linear Objective of the cutting-plane model and the box
  `|| x - x_bar ||_inf <= t`, i.e., a mixed-integer linear master with
  integer coordinates, which any :MILPSolver solves; `set_t( Inf )` removes
  the stabilization of the primal master, both proximal and trust region,
  leaving the cutting-plane one

- `Block::clear_channel( chnl )` empties the current level of an open
  channel, which stays open, and `Block::close_channel( chnl , force ,
  discard )` with `discard == true` deletes the level it would finalize
  instead of shipping it, so that nobody receives anything; with
  `Block::get_default_channel()`, this lets whoever issues an unbounded
  sequence of Modification with no net effect (e.g., a decomposition that
  rewrites the costs of its sub-Block at each iteration and restores them at
  the end) keep them off the other Solver of the Block. `GroupModification`
  gets the protected `clear()` it needs. `BlockModification_unit_test` covers
  the empty channel, the clear followed by new Modification, the discard of
  a nested level, of the whole channel and of the default one, and the path
  from a sub-Block

- `Solution::drop_physical_values( block , mod , dropped )`, the physical
  counterpart of `drop_dynamic_values()`: the :Solution of a Block reads a
  physical Modification of that Block that removed some of the elements it
  holds values of and drops them; the base class returns false

- `MasterProblemBlock::shift_cuts()`, which adds a given delta to the
  subgradient of a set of cuts of a component, the constant of each of them
  staying as it is: this is what a change of the linear part of a component
  does to its linearizations, so that the cuts need not be thrown away and
  asked again, which is what the interface of the master problem of 1.0
  forced one to do. The vertical rows are left alone, the domain not moving
  with the linear part, and the stored constant follows the subgradient
  wherever the representation makes it depend on it: rather than recovering
  the raw constant out of what is stored, which asks for undoing a different
  expression in each of the four representations, the shift is read off
  get_stored_constant() itself, which is affine in ( g , alpha ), so that
  evaluating it on the two subgradients with alpha = 0 leaves exactly the
  term that depends on g

- `Modification_test` checks, for the modifying methods of `ColVariable`,
  `FRowConstraint`, the `OneVarConstraint` family, `FRealObjective`,
  `LinearFunction` and the dynamic `Variable` and `Constraint` of a `Block`,
  whether the change is done and what is issued under each value of the
  `ModParam`, with and without a `Solver` listening and on a channel, the
  type and content of each `Modification`, and the edge cases (empty and full
  `Range`, empty and unordered `Subset`, adding nothing, removing
  everything); and, under eDryRun, that the modifying methods of those
  classes and of `DQuadFunction`, `QuadFunction`, `PolyhedralFunction`,
  `LagBFunction`, `BendersBFunction` and `C05SumFunction` change nothing and
  issue nothing

- `ClassFactory_test` asserts what it used to print: every factory of the
  core (`Block`, `Configuration`, `Solver`, `Solution`, `State`, `Change`)
  gives an object of the class asked for every class the core registers,
  whatever the blanks in the classname, and refuses a name nobody
  registered, or no name, with `std::invalid_argument`

- `MasterProblemBlock::keep_easy_duals()` and `restore_easy_dual()`: the
  duals of the rows of an easy component, and with them the reduced costs of
  its columns, are saved at each solve of the master and written back when
  they are asked for, as the primal of that component already was. The
  sub-Block of an easy component is a Block of the model, which any other
  Solver may write into between the solve and the question, so what it holds
  when asked is not what the master left there; they are saved only if
  whoever drives the master says that it wants them, that being a pass over
  the rows at every solve

- `MasterProblemBlock`, the master problem of a stabilized method as a Block
  of the core: the model a bundle method solves at every iteration is built,
  read and changed through the abstract representation, so that whichever
  Solver is attached to it solves it, and its comments speak of the Solver
  that drives the master and not of one of them in particular

- `C05SumFunction`, the `C05Function` that is the sum of a given set of
  `C05Function`: it computes them, combines their linearizations into its
  own, and is their `Observer`, so that what happens to a member is seen as
  happening to the sum. It looks inside a `GroupModification` of its members
  and says once what the ones that agree do to it, and it takes in a member
  that changes its own Variable by keeping the union of the lists

- `Solver::has_Solver()`, which tells whether the factory holds a `:Solver`
  with a given name, i.e., whether `new_Solver()` would build one rather than
  throwing: which `:Solver` are there depends on the modules the program is
  built with and on the external libraries each of them has found, so that
  whoever applies a configuration naming the `:Solver` of a module that is not
  there can leave that one out, and say so, rather than dying on it

- `Solution::drop_dynamic_values()`, which tells a Solution that the dynamic
  Variable or Constraint that were in some positions of a cell of a group of
  the Block it was read from, or of one nested in it, are no longer there: a
  `Solution` that holds one value per element of the group, as the values of
  the `ColVariable` of a `ColVariableSolution` and the dual values of the
  `RowConstraint` of a `RowConstraintSolution` are, drops the values of those,
  so that the ones that are left keep matching the elements that are left, and
  gives them back to the caller, who is typically holding a dual solution and
  has to know whether the multiplier of a row that is gone was zero. A
  `ColRowSolution` looks for the cell among the groups of the Variable and
  then among those of the Constraint. The cell is named by its address, and it
  is looked for in the Solution of the Block and then in those of the nested
  ones; the default implementation returns false, which says that what the
  Solution holds is only good for the Block as it was

- `AbstractBlock::write_is()`, which `print( out , 'I' )` dispatches: after a
  `CDASolver` has proved the model unfeasible and `get_dual_direction()` has
  written the unbounded dual direction into the Block, it writes the rows
  whose multiplier is not zero, each with its multiplier and its name, and
  the bounds of the columns the same way. It asks nothing of any Solver, the
  ray being in the Constraint of the Block; what it writes is the certificate
  the Solver has left and not the smallest set of rows with that property

- `AbstractBlock::write_mps()`, which writes what the Block holds as the MPS
  file `read_mps()` reads, `print( out , 'M' )` having thrown "not implemented
  yet" as well. It says what `write_lp()` says and in the same names, with the
  two differences the format makes: a row with both sides finite and different
  is one row with its second side in `RANGES` rather than two rows, and a row
  whose two sides are both infinite is left out, the format having no way of
  saying it. A number is written with the fewest digits that read back as
  itself, in both writers, the six digits a stream gives by default not being
  enough to make the trip

- `AbstractBlock::write_lp()`, which writes what the Block holds as the LP
  file `read_lp()` reads, `print( out , 'L' )` having thrown "not implemented
  yet"; `serialize()` uses it to fill the netCDF variable `Model` that
  `deserialize()` has always read, with `ModelType = 'L'`. The Objective, the
  rows that are `FRowConstraint` on a `LinearFunction`, the bounds a column
  has of its own tightened by the `:OneVarConstraint` written on it and the
  integer columns are written; a row with both sides finite and different
  goes twice, `<name>_up` and `<name>_lo`, the format having no two-sided
  row. The names are those the groups give, with the indices joined by
  underscores, so `name_of_cell()` and `for_each_named_as()` take the two
  separators as a parameter. An LP file has no notion of groups, so what
  travels is the model and not the way it is grouped

- `serialize()` and `deserialize()` of `ColVariableSolution`,
  `RowConstraintSolution` and `ColRowSolution`, which threw "not ready yet":
  the values of the static stuff go in `StaticValues` (`StaticDuals` for the
  duals) with `StaticValuesStart` saying where each group begins, which is
  how SMS++ writes a matrix with rows of different length; the dynamic ones
  have one level more, the cells of all the groups going in one such matrix
  and `DynamicCellsStart` saying which of those cells each group begins at. A
  `ColRowSolution` writes its two halves in the groups `VariableSolution` and
  `ConstraintSolution`, and the Solution of a nested Block goes in
  `NestedSolution_<i>`

- `inspection::name_of()` gives a Variable or a Constraint the name of the
  group it sits in, or the index of that group when it has none, followed by
  the indices of its cell in the grid and, when the cells are collections, by
  its position inside its own cell; `inspection::for_each_named_as()` walks a
  whole group handing over each element with its name, reading the shape of
  the grid once rather than once per element, and
  `inspection::for_each_named_as_any_of()` does it running a cascade of
  concrete types. `AbstractBlock::print()` prints the Variable and the
  Constraint that way, which is what tells which one of them a row of the
  model is written on

- `Block::get_size_variable()` and `Block::set_size_variable()`, through
  which a :Block declares a column standing for a size parameter that it
  writes into its own rows, a column it owns or one it is given, normally by
  its father, a Solver seeing only ordinary Variable and Constraint; the
  size parameter that is a datum goes through the methods factory instead.
  `PolyhedralFunctionBlock` takes one, the multiplier of `set_lambda()`,
  before or after its abstract representation exists, and keeps its
  coefficient in step with the global scale, in place, which
  `PolyhedralFunctionBlock_unit_test` checks

- the methods factory takes the data of a setter as a `std::span` as well
  (`MF_dbl_sp`, `MF_int_sp` and the `MS_sp_*` signatures), which lets the
  setter check the length of what it is given instead of reading past its
  end, and has query families, `QueryType` with the `MS_qry_*` signatures
  and `get_query_fs()`, through which a caller reads data back from a Block
  it knows by name only; the forms taking an iterator stay, and are meant to
  go once the setters of every module take a span

- `Block` keeps its Variable and its Constraint in groups: a group says the
  type of its elements, its shape and its name, and hands them over without the
  caller having to know the type of the container they sit in, the job the
  `un_any_*` machinery used to do. `BaseGroup::for_each_as()` walks them with
  one switch per group and a loop typed on the element, `for_each_run_as()`
  gives them one run of contiguous ones at a time, which is what a caller
  mapping an element back to its position from its address needs,
  `elements_are()` answers the question on the type once for the whole group,
  and `Block::for_each_variable_group()` and `for_each_constraint_group()` walk
  the static groups and then the dynamic ones. The order in which the elements
  come out is the storage order, and that is part of the contract:
  `tests_Group.cpp` fixes it

- a group knows the type of the container it views, not only that of its
  elements, and `get_container_as< C >()` hands it back when it is a `C` and
  `nullptr` when it is not: that is what tells a `std::vector< T >` from a
  `boost::multi_array< T , 1 >`, which have the same elements, the same
  layout and the same rank, and it is what the typed accessors of `Block`
  ask instead of `boost::any_cast`

- a group says how to build a container of its own type and shape in another
  Block, which is what `AbstractBlock::mirror()` needed the `boost::any` for,
  and whoever allocates a container says how it goes, so that a Block
  disposes of what it owns through its own groups

- `std::vector< std::vector< Var > >` can be registered as a group of
  Variable, as it already could be as a group of Constraint: the two sides
  now have the same list of shapes

- `Configuration_unit_test`, `BlockModification_unit_test`,
  `Objective_unit_test`, `Constraint_unit_test`,
  `LinearConstraint_unit_test`, `PolyhedralFunction_unit_test`,
  `LagBFunction_unit_test`, `BendersBFunction_unit_test` and
  `Misc_unit_test`, and new cases in `AbstractBlock_test`,
  `AbstractPath_test`, `C05SumFunction_test`, `Group_test`,
  `LinearFunction_test`, `QuadFunction_test` and `Solution_test`: they check
  the edge cases of the core, i.e., empty and full `Range`, empty and
  unordered `Subset`, Variable and Constraint added and removed (all of them
  at once too), empty groups, Blocks, boxes and files, Blocks with no Solver
  attached, the netCDF round trip of each object that has one and malformed
  input

- `LagBFunction_unit_test` also checks the columns of the Lagrangian term
  that the Lagrangian costs are computed from, as `get_A_by_col()` gives
  them, against the ones computed by hand when the Lagrangian pairs are set
  (once and twice), added and removed (all of them, a `Range`, an ordered
  and an unordered `Subset`, a single one), and on the edge cases (empty
  `Range` and `Subset`, a `Range` past the end, a wrong index, no pair at
  all)

- `PolyhedralFunction_unit_test` also checks the edges of every method of
  `PolyhedralFunction` taking a `Range` or a `Subset` (empty, to the end,
  past the end, covering everything, unordered), with the `Modification`
  each change issues, the functions with no row, no Variable or neither,
  the vertical rows, the names of the global pool, which follow the rows and
  the `State` puts back, and the netCDF round trip of the vertical flags and
  of the functions with no row or no Variable

- `DQuadFunction_test` checks `DQuadFunction`: the value, the gradient whole
  and in part, dense and sparse, the Hessian and the convexity, the
  coefficients and the Variable changed by `Range` and by `Subset` at their
  edges, and the `Modification` each change issues

- `AbstractBlock_test` checks the edges of adding and removing dynamic
  Variable and Constraint: adding nothing, empty, reversed and out-of-range
  `Range`, empty, unordered and out-of-range `Subset`, removing everything,
  lists in the cells of a vector, the group and the `Block` of the elements,
  the `BlockModAdd` and `BlockModRmv*` sent, and the stuff a removed element
  was active in

- `Configuration_unit_test` also compares field by field what is read with
  what was written for the pairs of numbers and the nested
  `SimpleConfiguration`, the meta-configuration mapping a classname to a
  `Configuration` with its `*file.txt` and `*file.txt +` entries, the
  `ComputeConfig` applied to a `ThinComputeInterface`, the ten slots of a
  `BlockConfig` and what its `print()` writes, the `:BlockConfig` with the
  handlers of the Objective, of the Constraint and of the sub-Block, and
  `RBlockSolverConfig`

- `NetCDF_test` writes to a netCDF group and reads back the rows, the bounds
  and the `FRealObjective` of an `AbstractBlock`, the
  `PolyhedralFunctionBlock`, the `BendersBFunction` with its sub-Block and
  the `LagBFunction` with its inner Block and its Lagrangian term, the empty
  cases included, the LP files `read_lp()` has to refuse, and the `State`
  of the `PolyhedralFunction`, of the `BendersBFunction` and of the
  `LagBFunction`, both the one of `get_State()` and the one written by
  `serialize_State()`, with the core alone

- the netCDF format of `LagBFunction`, whose `serialize()` and
  `deserialize()` threw: the inner Block in the group `Block`, with the
  original costs of its Objective, and the Lagrangian term as g( x ) = A x
  + b, A in the sparse format of the matrix of a `BendersBFunction` with an
  `AbstractPath` to the column of each coefficient in place of its index;
  as for the other :Function, the multipliers y are not in the format, and
  the new `LagBFunction::set_variables()` gives them to the functions read.
  `serialize()` also puts back the Lagrangian costs it takes out of the
  inner Block to write it, which it restored as the original ones

### Changed

- `AbstractBlock::mirror_forward_Modification()` takes how the copy issues
  the Modification of its changes (eNoMod by default, as before), follows
  also the Variable added to or removed from a Function, the relaxing and
  enforcing of a Constraint, the Variable of a OneVarConstraint changed, and
  the dynamic Constraint added or removed and the dynamic ColVariable added,
  changes the copy in place rather than replacing its Functions, writes it in
  its sized form under a size Variable, and takes a physical Modification as
  one with nothing to do; `mirror()` copies whether a Constraint is relaxed

- an FRowConstraint and an FRealObjective say what they read of the
  Modification of their Function (`concerned()`): the changes of the set of
  its Variable always, those of its values only if their Block reads the
  coefficients of the Constraint or the Objective; `LinearFunction`,
  `DQuadFunction` and `QuadFunction` ask `issue_mod()` with the kind
  (`Function::eModFVars`, `Function::eModFValues`), so that under eNoBlck
  they do not build a change of values that nobody reads, and a
  `FunctionMod` says `eModFValues` in `changes()`

- the feasibility checks of `Block::is_feasible()` and
  `Block::is_sol_feasible()` without a Configuration, neither given nor in
  the BlockConfig, accept the relative violation `Block::DefaultFeasTol`
  (1e-12) instead of none, so that a point feasible up to rounding is not
  declared infeasible

- `ColVariable::set_value()` on a fixed ColVariable leaves it as it is when
  the new value equals the fixed one up to a relative 1e-6, and throws
  `std::domain_error` otherwise; `Block::is_sol_feasible()` takes such a
  throw as an infeasible Solution

- the makefile of the library carries `C05SumFunction`, which was built by
  CMake alone

- `tests_Function` discards on purpose what the calls that must throw return,
  the compiler warning that a value was ignored where the point is that the
  call never gets to return one

- a `Solution` that holds a direction, given to a `Block` that does not know
  what a direction of its own is [see `Block::has_directions()`], is declared
  not feasible rather than written in the Variable and checked as if it were
  a solution, which could call a ray that is not one feasible; for the same
  reason `LagBFunction::check_Solution()` drops the entry of the global pool
  it cannot check instead of keeping it, since keeping a wrong entry costs a
  wrong answer while dropping a right one costs finding it again

- the elements of a static group whose cells are `std::vector` are numbered
  cell by cell, the position inside the cell plus the sizes of the cells
  before it, as those of a dynamic group whose cells are `std::list` already
  were and as `Block::ConstraintID` documents, rather than the grid read the
  other way around, `c + i * n` for the i-th element of the c-th of n cells.
  A `ConstraintID` naming a `Constraint` inside such a group therefore names
  another one now; no configuration file did, those groups being recent, and
  the documentation of `Block::ConstraintID` covers them from now on

- a `Variable` and a `Constraint` point to their group: the field that held
  the pointer to the Block holds the pointer to the group the element is in,
  the lowest bit telling the two apart, and `get_Block()` answers through the
  group; `get_Group()` gives the group, `nullptr` for an element in none. The
  Block sets it when it registers a group, when an element is added to a
  dynamic list it has registered, and takes it away when the group is
  replaced or reset and when the element is removed; `set_Block()` with the
  Block of the group leaves the element in it, any other Block takes it out,
  and a copy of a `Variable` has the Block of the original and no group.
  `inspection::get_element_index()` looks in the group of the element only.
  `f_Block` is no longer a protected field of `Variable` and `Constraint`, a
  derived class reading `get_Block()`, and a container has to be there,
  possibly empty, when its group is replaced or reset, since the Block walks
  it to take its elements out of the group: clearing it first, as every
  `:Block` of the umbrella does, is fine, deleting it first is not

- the four `std::vector< boost::any >` of `Block` are gone, and so are the
  four vectors of the names beside them: a Block keeps its Variable and its
  Constraint in its four vectors of groups alone. `get_static_variables()`,
  `get_dynamic_variables()`, `get_static_constraints()`,
  `get_dynamic_constraints()` and the four `get_*_name()` that returned the
  whole vector of the names are gone with them, replaced by
  `get_static_variable_groups()` and its three fellows;
  `get_s_const_name( i )` and `get_s_const_index( name )`, and the six like
  them, stay and read the name of the group. The typed accessors,
  `get_static_variable< T >( i )` and the 23 like them, keep their signature
  and read the group instead of the `boost::any`, so their callers do not
  change; one of them asked for the wrong type answers `nullptr`, which is
  what their documentation has always promised, instead of throwing
  `boost::bad_any_cast`, so that whoever was finding a mistake of type out of
  the exception now gets a null pointer, and finds it out later and elsewhere.
  `Vec_any`, `c_Vec_any` and `Vec_any_it` are gone from `SMSTypedefs.h`,
  which no longer includes `<boost/any.hpp>`

- `PolyhedralFunctionBlock::set_lambda()` is `set_size_variable()` with the
  checks it had, and adds the multiplier to the normalization constraint in
  place instead of giving the constraint a new LinearFunction, so that the
  constraint and its LinearFunction stay the objects they were

- `PolyhedralFunctionBlock`, in the "linearized dual" representation, issues
  the Modification of a row being added or removed inside a
  `VariableGroupMod`: a row of the PolyhedralFunction is a column of the
  abstract representation, i.e., one Variable plus one coefficient in each row
  it appears in, and the group lets a Solver having a column operation of its
  own use it instead of reading the change one row at a time, while a Solver
  that does not recognise the group takes it apart and sees exactly the
  Modification it saw before

- the layout of `Block` has changed, and `add_static_variable()` and the
  other 35 registration methods are templates, hence they live in the
  translation unit of whoever calls them: after updating, everything has to
  be rebuilt, not only `libSMS++`, and a stale object file is not a
  compilation error but a group without the means to copy itself, or a
  library that is a hybrid of two layouts

- `GroupAdapter.h` is gone, having been the scaffolding that read the
  `boost::any` while the consumers of them were converted one at a time, and
  so are `Block::refresh_*_group()`, which existed to rebuild a group after
  it was written into through its `boost::any`, and which nobody calls

- `BoxSolver::get_var_solution()` and `get_dual_solution()` write the
  solution each time they are asked for it, rather than only when `compute()`
  has not written it already, since something else may have written the
  ColVariable or the dual values in between; `get_dual_solution()` writes all
  the dual values whatever `intPDSol` says `compute()` writes, 0 for the
  Constraint that are not box ones, these being relaxed, and 0 for a bound
  that is not tight at the optimum (both of them when the cost is 0), rather
  than leaving what was there

- `Block::set_default_channel()` throws `std::invalid_argument` for a name
  that is not an open channel of the Block or of one of its ancestors, the
  only ones a Modification of the Block can reach; 0 is always accepted

- `AbstractPath::get_number_elements()`, `get_element()` and
  `get_resolved_indices()` throw `std::invalid_argument` for a node of type
  'B' selecting a nested Block that is not there, which was only an
  `assert()`

### Removed

- `Block::access_static_variable()` and its three companions: nobody calls
  them, the abstract copy of a Block asking its groups, and there is no
  boost::any left to hand out

### Fixed

- `PolyhedralFunction::modify_bound()` takes the all-0 linearization of the
  bound out of the global pool when the bound is eliminated (set to - INF
  for a convex function, + INF for a concave one), also when no
  Modification is issued: the pool kept it, with the infinite bound as its
  constant, so that a Solver reading the pool anew, as `BundleSolver` does
  when it is registered again to the Block, put a linearization with an
  infinite constant in its bundle and returned a wrong value

- the Modification of the inner Block of an easy component reach the master
  Solver of every `MasterProblemBlock` that has registered it, so that two
  `BundleSolver` with easy components can be attached to the same Block:
  each `MasterProblemBlock` records the father the inner Block had when it
  registered it, i.e., the `LagBFunction` or `BendersBFunction`, or the
  `MasterProblemBlock` of another Solver that had registered it before, and
  passes it the Modification, while `clear()` gives the inner Block back to
  that father or has the next `MasterProblemBlock` record it in its place.
  Before, each passed them straight to the Function, so that only the
  master that had registered the inner Block last saw them, and the other
  `BundleSolver` kept solving a stale copy of the component after a change
  of its costs, demands or bounds, declaring unbounded an instance that
  has an optimum

- `MasterProblemBlock::set_global_LB()` tells the Solver of the master that
  the multiplier r of the global lower bound row is freed (or pinned to 0
  again), as `set_f_lev()` does with that of the level row: a Solver that
  had loaded the master with r pinned kept it so, and a global lower bound
  set after that had no effect. With r free, the dual
  master divides its aggregate by the mass of all its rows, lambda + r [see
  `aggregate_mass()`], rather than by lambda alone, and the aggregated
  linearization error summed row by row has the term r ( F( x_bar ) - LB )
  of the global lower bound row: with lambda, z* and the errors of the rows
  were divided by 1 - r while the error read off the proximal objective was
  not, so that the model value of the step (`get_FiBLambda()`) came out
  positive and huge as soon as r was. With r = 0 nothing changes

- a Modification of the inner Block that has `LagBFunction` check its
  global pool is forwarded to the father of the `LagBFunction` also when
  nobody listens to the `LagBFunction`, which it was not

- the box of a coordinate that turns finite or infinite after the master
  has been loaded, e.g., because the trust region t does, tells the Solver
  of the master that its multiplier is free or fixed

- `LagBFunction` gives the variables that an inner `Block` adds to its
  `Objective` after the registration, as the original cost in
  `CostMatrix`, the coefficient they have entered the `Objective` with
  rather than 0: the Lagrangian costs of the following `compute()` were
  computed without it, and `cleanup_inner_objective()` brought back 0 in
  place of it (e.g., the weight of the clauses added to a sub-`SATBlock`)

- the LagBFunction reads the parameters of its inner Solver (`get_*_par()`
  and `get_dflt_*_par()`) at the index that the inner Solver gives them:
  they translated it the wrong way, adding the offset that they had to take
  away, so that they read another parameter or none, and an inner Solver
  with parameters of its own threw at the first that it did not have

- `LagBFunction::set_ComputeConfig( nullptr )` takes the LagBFunction back
  to its defaults: it read the parameters of the null ComputeConfig, and
  `set_default_inner_BlockSolverConfig()` now un-registers the Solver that
  the BlockSolverConfig of the last ComputeConfig has registered, while it
  touched none, since a BlockSolverConfig built from the inner Block and
  clear()-ed only removes the Solver that it has registered itself

- setting `intInnrSlvr` of a LagBFunction no longer adds a ComputeConfig
  with no Solver name to the clear()-ed copy of its BlockSolverConfig,
  which then tried to create a Solver "" when the LagBFunction was
  destroyed, i.e., whenever a ComputeConfig gave both a BlockSolverConfig
  and `intInnrSlvr`

- the MasterProblemBlock saves the dual values of the easy components after
  having asked them to the Solver of the master, and also in the dual form
  of the master: before, it saved whatever their rows held, which in the
  dual form was never written

- the inner Block of a LagBFunction issues its Modification even when no
  Solver is registered to it, as the LagBFunction needs them to keep its
  costs up to date: before, a change of the inner Block made before its
  first Solver was registered did not reach the LagBFunction

- `MasterProblemBlock::add_vars()` in the displacement form of the dual
  gives the easy components the x_bar part of the new coordinates in the
  Objective, which `set_x_bar()` updates from then on; without it, the
  easy terms of a new coordinate were in its coupling row only, and the
  Objective missed their contribution as soon as the centre moved along it

- `PolyhedralFunctionBlock` handles the Variable added to its
  `PolyhedralFunction`: a `C05FunctionModVarsAddd` derives from
  `FunctionModVars`, which is not a `FunctionMod` [see `Function.h`], and
  `add_Modification()` passed on only the latter, so that the code dealing
  with it was never reached. The linearized primal gives its rows the new
  columns, reading them at the end of each row of the matrix and not at
  its beginning, and the dual attaches the theta of the Block to the
  coupling rows of the new coordinates, which the father Block creates
  first [see `MasterProblemBlock::add_vars()`]; conversely, removing a
  Variable in the dual representation requires the father Block to have
  removed its coupling rows first, the surviving rows keeping their theta
  coefficients [see `MasterProblemBlock::remove_vars()`]

- `Block::close_channel()` takes the channel out of the Block before
  shipping its `GroupModification`, so that an exception thrown by whoever
  receives it no longer leaves the Block with a channel whose
  `GroupModification` has already been deleted

- a dynamic `Variable` active in more than one stuff is removed from all of
  them: `Block::remove_variable_from_stuff()` walked the active list of the
  `Variable` by index while each removal took the stuff out of that very
  list, so it skipped the next one, which kept a `Variable` then destroyed

- `ColVariable::is_active()` gives `Inf` for a stuff that is not in the
  active list, and `remove_active()` throws for it: they took the place
  where the stuff would be for the place where it is, giving the index of
  another stuff and removing it

- `Block::set_objective()` issues its `BlockMod` on the channel of the
  `ModParam`, which it ignored, so that on a channel it was dispatched at
  once instead of in the `GroupModification` of the channel

- `BendersBFunction` checks that the Solver of the sub-Block writes the dual
  value of every Constraint the linearization is made of, and throws if it
  does not: a Solver that gives the duals of only a part of the sub-Block
  (e.g., a `LagrangianDualSolver` whose components are solved by a dynamic
  programming) left the others with the value of a previous solve, and the
  cut was silently wrong

- `FRealObjective` and `FRowConstraint` pass to their Block a Modification
  that concerns it also when no Solver is attached: an "abstract" change
  issued with eModBlck before any Solver is registered, such as the
  scaling of the scenario objectives by their probability in
  `TwoStageStochasticBlock`, was dropped, and the "physical" representation
  of the Block (e.g., the start-up costs of a `ThermalUnitBlock`, which its
  DP solvers read) was left out of synch with the Objective

- `MasterProblemBlock::clear()` leaves the `PolyhedralFunctionBlock` of the
  hard components, which the master allocates itself, out of `v_Block`,
  rather than only forgetting the pointers: they used to stay
  in the master, where the next `CreateEmptyMP()` added the new ones beside
  them, and since a stale one carries no linearization its row
  `sum_i theta^k_i + gamma^k = lambda`, with `gamma^k` fixed to 0, forced
  `lambda = 0` and made the master infeasible from the second time it was
  built on. A Solver registered twice on the same Block, as the one that
  learns the step-size is at every epoch, therefore failed with
  "unrecoverable MP failure" on its second solve. They are deleted by the
  destructor, which is the only place that can: a Solver registered on the
  master keeps the `Variable` of the rows it has loaded and reads them again
  when it reloads the problem, so that freeing them any earlier is a read of
  freed memory. They used never to be deallocated at all

- `LagBFunction::set_par( intInnrSlvr , ... )` no longer dereferences the
  BlockSolverConfig of the inner Block when none has been given

- when dynamic Variable are removed from its inner Block, `LagBFunction`
  drops what each entry of its global pool holds for them before checking
  whether the entry is still feasible: what is left would otherwise be
  written on the Variable that have taken their place, and the check would be
  made on a point that is nobody's; an entry that cannot let them go is
  deleted, since what it holds only fits the inner Block as it was

- `RowConstraint::is_feasible()` on a collection of collections, e.g., a
  `std::vector< std::vector< FRowConstraint > >`, did not compile with MSVC,
  whose deduction does not match `C< D< T > >` against containers that also
  take an allocator; the overload now deduces those trailing arguments too

- a group hands out the vertical linearizations of its members one at a time
  from the first request, and no longer answers the first one with their sum:
  a vertical row of a member is a valid inequality of the domain of the group,
  the domain of the group being the intersection of those of the members, and
  the sum of two of them, while valid, is implied by the two of them together
  while the converse fails, hence weaker than either

- `C05SumFunction::set_seed()` sets the seed of the generator that draws the
  combinations of linearizations, which whoever forms the groups now provides:
  the seed was the size of the group, so that two groups of the same size,
  which is what a partition into groups of equal size gives, drew the very
  same sequence

- with a level row next to the proximal term, the primal form of
  `MasterProblemBlock` reads the aggregate linearization error with the mass
  mu = 1 + eta that the rows of each component share, and `get_lambda()`
  returns that mass, rather than 1: the error was smaller than the true one,
  which made the stopping tests optimistic and the noise reduction fire with
  an exact oracle

- the raw aggregate constant of a component counts the vertical rows with
  their multipliers, as the aggregate subgradient already did, so that the
  aggregate row is a valid one

- the dual form of `MasterProblemBlock` divides by that same mass what
  whoever drives the master reads, i.e., the aggregate subgradient, the
  aggregate linearization error and the step it induces: only the pure level
  case did, so with a level row next to the proximal term the aggregate came
  out mu times too large and the aggregate error turned negative, the
  doubly stabilized method failing on problems that the proximal one solves

- a change of an off-diagonal coefficient of a `QuadFunction` issues the
  Modification of a change of the quadratic part and not that of the linear
  one, a Solver reading the wrong one having rebuilt the row it did not have
  to and left the one it had to alone

- `Block::remove_dynamic_constraints()`, asked for the whole list with an
  empty subset and with no Modification to be issued, removed each Constraint
  from its active Variable twice, and the second time threw "remove_active()
  called on non-active stuff"; the second pass `clear()`s them, as the one
  taking a Range already did

- the message of `RowConstraintSolution::write()` named `read()`

- `LagBFunction` left the Lagrangian cost in the Objective of a Variable of
  its inner Block that had lost its last multiplier, whenever a change of
  structure in the same batch of Modification rebuilt the list of the
  coupled positions before the costs were written again: the position was
  dropped from the list while still holding `c + y_k a`, and the function
  kept that cost for good. A position whose cost in the Objective differs
  from its original one now stays in the list until the original cost is
  back

- `LagBFunction` ignored the removal of *all* the Variable of the Objective
  of its inner Block: `LinearFunction::remove_variables()` says it with a
  `C05FunctionModVarsSbst` whose subset is empty, and the LagBFunction read
  the empty subset as "nothing removed". Its table of the costs then went out
  of step with the Objective, and a Variable having a Lagrangian term that had
  to be put back in the Objective was lost, which gave a wrong value of the
  function; the empty subset is now read as the whole range

- `Observer::new_channel_name()`, when reusing a freed name, dereferenced
  `rend()` and erased the lowest free name rather than the one it handed
  out, which only shows when channels are closed out of order, as the
  grouped Modification of UCBlock do, and made the parallel tests of
  InvestmentBlock fail now and then with "Observer: wrong channel name"

- a `boost::multi_array` stored in the order of Fortran, or with indices not
  starting at 0, was accepted as a group and then read as if it were not:
  its cells were named after the wrong indices and its copy had another
  shape. Registering one now throws `std::invalid_argument`; no module
  registers one

- the unit tests check what they assert in every build type: the Release one
  defines NDEBUG, which turned each of their `assert()` into nothing, so that
  they passed whatever happened, and `AbstractPath_test` did not even walk
  the Block, the walk being inside an `assert()`; now that it does, it
  writes and reads back through netCDF one path in 8, many thousands to a
  file, rather than every path in a file of its own, which took 9 minutes

- `RowConstraint::is_feasible()` on a collection of collections of
  RowConstraint, and on a `boost::multi_array` of collections, took them as
  const while each RowConstraint has to be computed, so that it did not
  compile as soon as it was used

- `BendersBFunction` kept the dual solutions of its global pool when the
  Constraint of the sub-Block changed, adding and removing alike, while a
  removal takes a dual variable away and what is left satisfies the dual
  constraints only if that variable was zero. An addition keeps the pool, the
  new dual variable being feasible at zero; a removal keeps the entries whose
  multiplier of the rows that went was zero, dropping it from the dual
  solution they hold [see `Solution::drop_dynamic_values()`], and deletes the
  others. The rows are still alive inside the `BlockModRmv` while it is being
  processed, which is what makes the multiplier readable at all, and the whole
  pool goes when the Modification does not say which rows went or a Solution
  of the pool cannot drop them

- `LagBFunction` marked no Solution as written in the inner Block after
  checking one of the global pool against a Block that is not
  `is_sol_feasible_physical()`: the check goes through the Variable there,
  and what is put back is only as complete as the Solution the Block hands
  out

- the check of a Solution against a Block, which is what the default
  `is_sol_feasible()` and `is_sol_optimal()` do, silently skipped putting
  back what the Variable held when the Block could not hand out its current
  Solution, leaving it with the checked Solution written in it; it now
  throws instead

- `BoxSolver` writes the dual value of a tight bound as minus the derivative
  of the Objective there, which it wrote with the wrong sign, and in the two
  linear cases of the minimization it writes it on the bound that is tight,
  which was the other one

- `BoxSolver` adds `x ( a x + b )` to the value for a Variable that does not
  belong to its Block, which stays fixed, rather than `a ( a x + b )`

- `BoxSolver::compute()` on an empty box sets the maximum and the minimum
  value to - INF and INF, those over an empty set, rather than leaving those
  of the previous solve

- `BoxSolver` forgets its solution when the sense of the Objective changes,
  which it kept as the solution of the new sense

- `BoxSolver::get_var_solution()` on a problem that is `kUnbounded`, for
  which `has_var_solution()` is true, gives a feasible value of each
  unbounded Variable, as `compute()` does, rather than throwing "unexpected
  unboundedness"

- `Block::open_channel()` leaks no `GroupModification` when it throws

- `Block::close_channel()` passes on the outermost `GroupModification` of the
  channel, the nested ones being owned by the one they are nested into,
  rather than the current one, which was then owned twice

- `BlockConfig`'s move constructor moves the Configuration of the structure
  too, which it left in the moved-from object

- `BlockConfig::serialize()` and `BlockSolverConfig::serialize()` on a
  problem file write the groups `Prob_<i>/BlockConfig` and
  `Prob_<i>/BlockSolver` that `Configuration::deserialize()` reads, rather
  than `Config_<i>/BlockConfig` and `Config_<i>/SolverConfig`, and
  `BlockSolverConfig::deserialize()` reads them there

- `Configuration::deserialize()` on a problem file reads the BlockSolver of
  `idx < 0` in the group `Prob_<-idx-1>`, as the documentation now says,
  rather than `Prob_<1-idx>`

- `Configuration::deserialize()` on a stream gives nullptr for a `*` followed
  by the end of the stream, as for one followed by whitespace

- `SimpleConfiguration< std::map< std::string , Configuration * >
  >::deserialize()` empties the map before reading, and reads as many entries
  as the file has, rather than as many as the map had, whose deleted
  Configuration it kept

- `SimpleConfiguration< std::vector< Configuration * > >` writes and reads
  its classname, which the factory needs to read it back, and a nullptr in it
  is written as a missing group and read back as nullptr, rather than
  dereferenced

- `ComputeConfig::set_par()` of a vector parameter that is not there yet
  writes into the new entry, rather than past the end of the list

- `ComputeConfig::load()` of a stream that ends before the flags leaves
  `f_diff` false, as `clear()` does, rather than true

- `OCRBlockConfig::get_right_BlockConfig()` builds the BlockConfig out of the
  Block, while the `const Block *` it has was converted to the `bool` of the
  constructor that takes `diff`, so that nothing was got

- `AbstractBlock::write_lp()` writes the lower bound of every column,
  `-infinity` included, since the format reads a column whose lower bound is
  not written as one with lower bound 0

- `AbstractBlock::read_lp()` reads the constant term of the Objective and of
  the rows, the latter moved to the side, a column that is only named in the
  Bounds, General or Binary sections, an Objective with no term and a file
  that ends right after its End

- `AbstractBlock::read_lp()` throws `std::invalid_argument` on a file that
  ends before its End, where it looped forever

- `AbstractBlock::deserialize()` gives the nested Blocks it reads the
  AbstractBlock as their father

- `AbstractPath::set_last_node_subset()` with an empty subset selects
  nothing, rather than what the node selected before, an empty subset being
  how a node says it has none

- `ColVariableSolution::deserialize()` and
  `RowConstraintSolution::deserialize()` read the dynamic groups out of
  `DynamicCellsStart` also when no group has a cell, in which case
  `DynamicValues` (`DynamicDuals`) is not written, rather than losing them

- the empty `clone()` of `ColVariableSolution`, `RowConstraintSolution` and
  `ColRowSolution` keeps `is_direction()`, as
  the documentation of `Solution::is_direction()` says a clone does

- `map_active()` of `ThinVarDepInterface`, `LinearFunction` and
  `DQuadFunction`, with `ordered == true`, maps a Variable only to the active
  one that is that very Variable, and throws only if one of those given is
  not active, rather than mapping a Variable that is not active to the next
  one and throwing when the active Variable are more than those given

- the copy and move assignments of the iterators of `ThinVarDepInterface`
  delete the iterator they replace, which leaked, and do nothing on a
  self-assignment

- `DQuadFunction::get_hessian_approximation()` and
  `QuadFunction::get_hessian_approximation()` put the i-th diagonal term in
  position ( i , i ), rather than all of them in ( 0 , 0 ), in a matrix of
  the right size

- `DQuadFunction::get_linearization_constant()` subtracts `a x^2` rather than
  `a^2 x`

- `DQuadFunctionModSbst` sorts its coefficients together with its unordered
  subset, so that each stays with its Variable

- `QuadFunction`'s constructor refuses a non-diagonal term whose larger index
  is out of range, which it checked on the smaller one

- `QuadFunction::add_nd_term()` and `modify_term()` refuse a diagonal term,
  and issue a `QuadFunctionModSbst` whose subset is increasing, as they say
  it is, with the Variable in the same order

- `PolyhedralFunction::get_linearization_coefficients()` on a Range starts
  from `range.first` rather than from 0

- `PolyhedralFunction::get_linearization_coefficients()` on a Subset reads
  the coefficient of each index in the subset, rather than the next one, and
  writes the dense output in the order of the subset rather than at the index

- `PolyhedralFunction::remove_variables()` on a Subset compacts the Variable
  and the rows of A, which `compact()`, taking its vector by value, left as
  they were

- `PolyhedralFunction::modify_rows()` and `modify_constants()` on an
  unordered Subset permute the rows and the constants along with it, which
  were left in the order given

- `PolyhedralFunction::delete_rows()` on a Subset takes the index
  `get_A().size()` as the bound and resets it, as documented, rather than
  throwing

- `PolyhedralFunction::put_State()` of a State with a smaller global pool
  empties the names that the State does not have, and updates the largest
  name in the pool

- `PolyhedralFunction::compute_new_linearization()` does not give the flat
  row of a bound that is not set as a linearization

- `PolyhedralFunction`'s constructor sets `AAccMlt` to its default, which was
  not initialized

- the documentation of `PolyhedralFunction` gives the `type()` of the
  Modification that `modify_rows()`, `modify_constants()` and `delete_rows()`
  issue, `NothingChanged` when no modified row is in the global pool and
  `GlobalPoolRemoved` for a deletion, and says that `delete_rows()` on a
  Range leaves the bound alone

- `LinearConstraint::add_variables()` and `add_variable()` with no
  Modification issued register the row in its new Variable, which is
  otherwise done by whoever reads the Modification

- `LinearConstraint::print()` compiles, having called a `value()` that no
  class has, which no build noticed since no file of the library includes the
  header

- `FRealObjective::remove_variables()` and
  `FRowConstraint::remove_variables()` on an empty Subset with no
  Modification issued take the Objective or the row out of the active list of
  all its Variable, the empty Subset meaning all of them

- the `remove_variable*()` of `FRealObjective` and `FRowConstraint` do not
  dereference a missing Block

- `LBConstraint`, `UBConstraint`, `NNConstraint`, `NPConstraint` and
  `ZOConstraint` read their Variable through `lb()` and `ub()`, which give 0
  when there is none, rather than dereferencing it

- `abs_viol()` and `rel_viol()` of `LBConstraint`, `UBConstraint`,
  `NNConstraint`, `NPConstraint` and `ZOConstraint` are 0 on a satisfied or
  infinite side, rather than negative or - INF, and `rel_viol()` divides by
  `max( 1 , |side| )`

- `Observer::issue_pmod()` is false for `eNoMod`, which it took as asking for
  a physical Modification

- `BendersBFunction::deserialize()` reads a matrix in sparse form into the
  matrix it builds, rather than into the rows of the current one

- `BendersBFunction::delete_rows()` finds the rows of A to delete by their
  position, rather than by their being empty, since with no active Variable
  every row is empty and all of them went

- `BendersBFunction::serialize()` in sparse form writes the number of
  nonzeros of every row, including the rows with none after the last nonzero

- the documentation of `BendersBFunction::modify_constants()` and
  `modify_constant()` says that the shift is `NaNshift`, which is what they
  issue, the sign of the change depending on the side of the row and on the
  sense of the inner Block

- `LagBFunction` clears the multipliers in the columns of the cost matrix
  when it deletes all its Lagrangian terms, which kept referring to the
  deleted ones

- the documentation of `Block::remove_dynamic_constraints()` says that a
  removed Constraint is `clear()`-ed in the destructor of the `BlockModRmv`
  when one is issued, so that whoever reads it can still read the Variable
  the Constraint was active in, rather than saying that this information is
  gone

- the default `ThinVarDepInterface::remove_variables( Range )` accepts a
  Range that ends at the last active Variable, as its documentation says,
  while it threw for it

- the modifying methods of the core that take a `ModParam` honour eDryRun,
  returning at once without changing anything and without issuing anything:
  those of `Variable`, `ColVariable`, `Constraint`, the `OneVarConstraint`
  family, `FRowConstraint`, `Objective`, `FRealObjective`, `LinearFunction`,
  `DQuadFunction`, `QuadFunction`, `PolyhedralFunction`, `LagBFunction`,
  `BendersBFunction`, `C05Function`, `C05SumFunction`, and
  `Block::set_objective()`, `add_dynamic_*()` and `remove_dynamic_*()`, the
  latter leaving also the stuff of the removed Variable alone. They looked
  at the `ModParam` only to decide whether to issue the Modification, so
  that under eDryRun the change was done all the same, silently

- the `remove_variable*()` of `FRowConstraint` and of `FRealObjective` keep
  eModBlck: the Modification of the Function is issued, and reaches the
  Block, also when no Solver is listening, while they turned eModBlck into
  eNoMod when the Block had no one there, so that the Block never learnt of
  a change it was concerned by

- the `remove_variables( Range )` of `FRowConstraint` and of
  `FRealObjective`, when no Modification is issued, cut the Range to the
  number of active Variable, as the Function does, while a Range up to
  `Inf` made them read past the end of the Function

- removing Variable from a `PolyhedralFunction` also takes their columns out
  of the aggregated linearizations of the global pool, which kept them and so
  gave the coefficients of other Variable

- `PolyhedralFunction::modify_rows( Subset )` checks the size of all the
  rows before changing any

- `PolyhedralFunction::delete_rows( Subset )` deletes the rows by position:
  it marked them by emptying them and then erased every empty row, so that
  with no Variable, where all rows are empty, it erased all the rows of A
  from the first deleted one on while b lost only the right ones

- `PolyhedralFunction::add_rows()` given no row returns silently, as the
  other methods given nothing to do, rather than issuing a
  `PolyhedralFunctionModAddd` with no row

- `PolyhedralFunction::set_par( intGPMaxSz , ... )` shrinking the pool to
  just the names in use loses nothing and issues nothing: it took the last
  name in use for lost, and the changes of the rows then no longer followed
  it

- `PolyhedralFunction::add_variables()` to a function with Variable but no
  row only adds the Variable, where an assert aborted a build without NDEBUG;
  there and in `add_variable()` the new coefficients must be one per row, and
  are refused otherwise, `add_variable()` having read past the end of a short
  vector and made rows of the wrong size in a function with no row

- the netCDF format of `PolyhedralFunction` has the optional variable
  `PolyFunction_Vert` with the vertical rows, which `serialize()` writes when
  some row is vertical and `deserialize()` reads, a file without it giving
  all the rows diagonal: they used to come back all diagonal

- `DQuadFunction::remove_variables( Range )` of a part of the Variable with
  the Modification issued no longer writes past the end of the vector of the
  removed Variable, whose loop tested an iterator that never moved

- `DQuadFunction::modify_linear_coefficients()` and
  `LinearFunction::modify_coefficients()` pass to the Modification only the
  part of `NCoef` they use, with a `Range` cut at the end as with a longer
  `NCoef`: the Modification refused a `delta()` longer than its Variable and
  the call threw after the coefficients had been changed. With a `Subset`,
  they and `DQuadFunction::modify_terms()` check all the indices before
  changing anything

- the `load()` of `OBlockConfig`, `CBlockConfig` and `RBlockSolverConfig`
  accept the `*` they document for no `ComputeConfig` of the Objective, of a
  Constraint and no `BlockSolverConfig` of a sub-Block, on which they threw

- `Configuration::deserialize( std::istream )` deletes the `Configuration` it
  has built when reading its body, or merging the overrides of a `*file.txt
  +`, throws, while it leaked it

- every string of a netCDF file is read with the new `get_var_values()` of
  SMSTypedefs.h, which reads the `char *` that the netCDF library allocates for
  each string, copies it and gives it back with `nc_free_string()`, and which
  the `deserialize()` helpers of the scalars, of the vectors, of the
  multi-dimensional arrays and of the matrices use too: so are read the names
  and values of the parameters of `ComputeConfig`, the text of the model of an
  `AbstractBlock`, the keys of the meta-configuration, the name of the group of
  each Constraint of a `CBlockConfig` and the ids of the sub-Block of
  `RBlockConfig` and of `RBlockSolverConfig`, which were read into the
  `std::string` objects themselves, and the name of each Solver of
  `BlockSolverConfig`, which leaked

- the extra slot of the body of a `*file.txt +` override is optional also
  inside a meta-configuration: `ComputeConfig::merge_overrides()` leaves in
  the stream a next token that is neither a `*` nor the name of a
  `Configuration`, i.e., the next key of the map, which it read as the
  classname of the extra `Configuration` and threw

- `BlockConfig::print()` writes the format that `load()` reads, with the
  version of the format, a `*` for each empty slot and the name of each slot
  as a comment

- `BlockConfig` and `BlockSolverConfig` written in an eProbFile go in the
  `Prob_<i>` group of the last Block written if it has no `BlockConfig`
  (`BlockSolver`) yet, and in a new one otherwise, rather than always in a
  new one; `Configuration::deserialize( netCDF::NcFile , idx )` and
  `BlockSolverConfig::deserialize( netCDF::NcFile , idx )` also take the
  groups `Config_<i>/BlockConfig` and `Config_<i>/SolverConfig` that older
  eProbFile have

- `AbstractBlock::write_lp()` writes every column in the Objective, with a
  zero cost if it has none, so that `read_lp()`, which numbers the columns
  in the order it meets them, gives them back in the order they have in the
  Block, which an `AbstractPath` to one of them relies on

- `AbstractBlock::read_lp()` throws `std::invalid_argument` also on a word
  out of its place, e.g., a row with no name or a sign with no term after
  it, and on a number that is not one; it reads a bound with the sense
  turned (`u >= x >= l`), `-inf` and `inf` in any case, and the rows in
  their order rather than by name, and it deletes what it has built when it
  throws

- `BendersBFunction::deserialize()` takes the number of active Variable out
  of `NumVar` when it has none, as its documentation says, so that
  `Block::new_Block()` of a `BendersBFunction` with columns works: it threw
  unless `NumVar` was the number it had, 0 in a new one; a sparse A whose
  `NumNonzeroAtRow` adds up to more than `NumNonzero`, or whose `Column`
  goes past `NumVar`, is refused rather than read out of bounds

- `put_State()` of `BendersBFunction` leaves no linearization in the places
  of its global pool past those of the State (the copy kept their
  constants), and moving a State in a `BendersBFunction` whose global pool
  is smaller no longer writes past the end of it

- `LagBFunction::serialize_State()` writes `LagBFunction_Value` and
  `LagBFunction_Convexified` as `LagBFunctionState::serialize()` does: the
  constants of the linearizations were read back as 0

- `LagBFunction::put_State()` leaves `LastSolution` undefined: a global pool
  that grew to the size of the State took the Solution of the inner Block
  for that of the first entry, and computed its constant from the Block
  rather than taking the one of the State

## [0.7.1] - 2026-09-13

### Fixed

- a direction is checked against a quadratic row too, the sign of d^T Q d
  deciding whether the row bounds it

## [0.7.0] - 2026-09-12

### Added

- `AbstractBlock::mirror()`, which builds the AbstractBlock as a copy of the
  abstract representation of any other Block: one ColVariable per
  ColVariable, one Constraint per Constraint and an Objective, the groups
  keeping their shape and their order and the inner Block being copied
  recursively, with a Constraint of the copy written in the Variable of the
  copy and a Variable living outside the mirrored subtree shared with the
  original. The copy knows which object of the original each of its own
  corresponds to, hence it moves solution information in both directions
  [see `mirror_read()` and `mirror_write()`] and applies to itself a
  Modification the original issues [see `mirror_forward_Modification()`],
  which is what an `UpdateSolver` attached to the original does by itself.
  What cannot be written on other Variable, which is any Function but a
  LinearFunction and a DQuadFunction, is left out and recorded [see
  `get_mirror_issues()`], so that the copy is then a relaxation and whoever
  asked for it can see that it is; the objects of each group are counted on
  both sides, so that a group of a shape the copy does not reproduce is
  recorded as well rather than quietly holding fewer objects

- the default implementation of `Block::map_back_solution()`,
  `Block::map_forward_solution()` and `Block::map_forward_Modification()`
  serves the AbstractBlock that has mirrored the Block, so that every Block
  has a R3 Block of itself without having had to write a line for it

- `Block::access_static_variable()` and its three companions, which give the
  group of Variable or Constraint as the boost::any holding it, so that code
  building a Block out of another one can install a group whose type it only
  knows at run time

- `ThinComputeInterface::print_parameters()`, which prints the name, the
  current value and the default one of every parameter, walking the six
  index spaces; for a class whose index space extends over that of a
  wrapped ThinComputeInterface it shows what the wrapped one has been
  given, which is what one needs to see when a parameter is suspected of
  not arriving where it was meant to

- `QuadFunction::remove_variables( Subset )`, so that a bunch of Variable can
  be removed in one call rather than one at a time

- `Block::set_structure()`, which decides the *structure* of a Block, i.e.,
  its tree of sub-Block, as opposed to its *formulation*, i.e., what its
  abstract representation encodes; `set_BlockConfig()` calls it as soon as it
  has digested the BlockConfig, hence before anything is generated and before
  any Solver is attached

- `BlockConfig::f_structure_Configuration`, the Configuration that
  `set_structure()` reads, which is the first one of a BlockConfig, since the
  structure comes before everything else

### Changed

- the text format of a BlockConfig carries a version number right after the
  differential flag, so that a file in the previous format is refused with a
  message rather than being read with all its Configuration shifted by one
  slot; every BlockConfig file has to be converted

- the version of the module is the git tag of its repository, or the
  VERSION.txt of a release tarball, and the shared library carries it: its
  SONAME is major.minor while the major is 0, and it is installed with an
  RPATH relative to itself, so that an installed tree keeps working wherever
  it is moved

### Fixed

- `LagBFunction::cleanup_inner_objective()` restored the original costs by
  rewriting the whole vector of coefficients, i.e. a Range spanning every
  variable of the inner Block. A :Block is entitled to refuse a change on
  some of its own, and ThermalUnitBlock does so for the schedule-deviation
  variables on the range rather than on the value: it therefore refused a
  restore that left those coefficients exactly where they were, which is
  what the AC instances of the test battery died on. Only the coefficients
  that actually differ are written now, as a Range when they are contiguous
  and as a Subset otherwise, mirroring how the Lagrangian costs are written

- `QuadFunction::remove_variables( Range )` computed the shift of the
  non-diagonal terms out of one Variable more than it was removing, kept the
  terms of the last removed one and, whenever an Observer was listening, spun
  in an infinite loop while collecting the names of the removed Variable

## [0.6.0] - 2025-12-12

### Added

- SimpleConfiguration< std::pair< std::string ,
  Configuration * > >

- set\_caller() method to DataMapping

- strLogFileName string parameter in Solver

- ::deserialize for std::vector< std::string >

- [huge] new parameter intPushCostToOwner in LagBFunction
  allows to decide whether the Lagrangian term is added
  to the "root" inner Block (as previously) or rather
  in the [Linear/DQuad]Function of the Block where the
  ColVariable is defined

- added full netCDF file support for State

- un\_any\_thing\_OneVarConstraint\_*

- added full netCDF file support for Configuration

- updated interface to handle two-nested std::vector

- range_index field in AbstractPath

- updated SMSTypedefs to handle
  boost::multi\_array< std::vector< T > , K >

- added couple SimpleConfiguration

- added full netCDF file support for Solution

- support for arm64 under MacOS

- parameter to select the Solver of the inner Block in
  BendersBFunctio

- Block::almost\_deserialize()

- [huge] QuadFunction for non-diagonal general quadratic
  functions

- DQuadFunctionModVarsAddd

- support for reading .lp and .mps files in AbstractBlock,
  comprised handling of QP problems

### Changed

- parameter in set\_ComputeConfig() is now const

- extended CLANG_1200_0_32_27_PATCH to all
  un\_any\_thing\_*, not only un\_any\_thing\_0

- Solution is no longer pure virtual (useful to define
  empty placeholder Solution)

- removed support for x86-64 under MacOS

- almost complete rehaul of makefiles (but more is needed)

- moved vectors for parameters inside methods

### Fixed

- fixed conceptual flaw in LagBFunction: getting an empty
  Solution from the Block and accumulating all the
  Solution of a convex combination was not the right
  approach according to Solution definition, and in fact
  it was miserably failing with UnitBlockSolution

- removed memory leak in LagBFunction

- catastrophic bug in RBlockSolverConfig::apply()

- g++ issue with SMSpp_ensure_load

- dynamic destructor of SimpleConfiguration< stuff >

- map_active() in most *Function (added in BendersBFunction)

- many minor and major flaws

## [0.5.3] - 2024-02-29

### Added

- "father of LagBFunction" mechanism

- AbstractBlock::read_lp()

- AbstractBlock::read_mps()

### Changed

- adapted to new CMake / makefile organisation

### Fixed

- flaw in DQuadFunction

- template arguments handling in SMSTypedefs.h

- BendersBFunction::delete_rows()

- badly mangled LagBFunction::InnerSolver

## [0.5.2] - 2023-05-17

### Added

- C05Function uses Function::set_par

- RowConstraint::is_feasible()

### Changed

- definition of RowConstraint::rel_viol()

- feasibility check in AbstractBlock

### Removed

- Constraint::is_feasible()

### Fixed

- dynamic cast in put_State() (BendersBFunction, LagBFunction, and
  PolyhedralFunction)

- copy constructor of BlockConfig

## [0.5.1] - 2022-06-28

### Added

- added ThinVarDepInterface::map\_index()

- added `is_feasible()` and `clear()` also for std::list,
  std::vector< std::list > and boost::multi_array< std::list >

- added generic `is_feasible` methods for Variable and Constraint types

- added RelaxationSolve concept

- added Change concept

- added ::deserialize() for std::string

- added Objective::eUndef as default value for get\_objective\_sense()

- added not\_ModBlock and un\_ModBlock

- added `clear_constraints` methods

- added INFRange

- added Solver::pop() and Solver::mod_clear()

- added ::deserialize() for matrix with fixed-length and variable-length rows

- added get\_constant\_term() in RealObjective

- computation of Lipschitz constant in LagBFunction

- passthrough" feature in LagBFunction where the set_par() and related
  mechanisms can be used to directly set the parameters in the inner Solver

### Changed

- dynamic Constraint not clear()-ed on deletion if they are shipped to a
  BlockModRmv; clearing is now done in the destructor of the BlockModRmv,
  so that the information about the set of active variable can still be
  "seen" by the Solver handling it. this turns out to be crucial for
  CPXMILPSolver to handle deletion of OneVarConstraint, but may be useful
  in general

- reworked channel management: now open\_channel() and close\_channel()
  suffice. added open\_if\_needed() and close\_if\_needed() versions

- avoided un-necessary Modification in PolyhedralFunctionBlock

- changed load/print stream interface

- restored default true to optional in SMSTypedefs.h

- significant rehaul of ::deserialize() functions

- better management of ::deserialize() functions with checks about the
  types that are being deserialized

- complete redesign and significant enhancement in BoxSolver: now properly
  handles multi-level f_Block and Variable not belonging to it

### Fixed

- too many bugs to count

## [0.5.0] - 2021-12-08

### Added

- AbstractBlock can read MPS files.

- State (representation of the state of a ThinComputeInterface).

- BendersBFunctionState, LagBFunctionState, and PolyhedralFunctionState.

- Two new SimpleConfiguration.

- VariableGroupMod.

### Changed

- Computation of linearization constant in BendersBFunction.

### Fixed

- Bugs in LagBFunction.

- Multiplier in sum() of RowConstraintSolution and ColVariableSolution.

- get_*_index()/element() in BlockInspection.

- Bugs in BoxSolver.

- Flaw in AbstractBlock::is_feasible().

## [0.4.0] - 2021-02-05

### Added

- Some unit tests.

- Configuration header SMSppConfig.h.

- Rather large changes in LagBFunction, added LagBFunctionMod.

- Added VariableMod::old_type() and supporting methods.

- Cleaner style for un_any_thing macros.

- Implemented AbstractBlock::is_correct().

- Significant rehaul of handling "stealth" obj variables addition in
  LagBFunction: Variable addition is now performed batch in compute()
  rather than real-time when dealing with Modification.

- Added ColRowSolution.

- Significant improvements in load()-ing of Configurations,
  graciously terminating if the stream eof()-s.

- Added vectors in Configurations.

- Defined SMSpp\_classname\_normalise().

- LagBFunction now supports DQuadFunction Objective.

- Added InnrSlvr parameter in LagBFunction.

- Updated DataMapping Dealing with the in which SetFrom is empty when
  producing error messages.

- ThinVarDepInterface now has get_Block().

- Added BoxSolver.

- Updated serialization of BendersBFunction.

### Fixed

- Compilation error in DataMapping with GCC.

- Too many individual fixes to list.

## [0.3.2] - 2020-09-16

### Fixed

- Compilation error in DataMapping.

## [0.3.1] - 2020-09-16

### Fixed

- Bug in *BlockConfig::clear().

## [0.3.0] - 2020-09-16

### Added

- Support for concurrency.

- [O][C][R]BlockConfig for configuring also the Objective, Constraint, and
  sub-Block, recursively.

- RBlockSolverConfig for configuring the Solver of the sub-Block, recursively.

### Changed

- New configuration framework.

## [0.2.0] - 2020-03-06

### Added

- Name to Block

## [0.1.1] - 2020-02-10

### Fixed

- Compilation error in unit tests.

## [0.1.0] - 2020-02-10

### Added

- First test release.

[Unreleased]: https://gitlab.com/smspp/smspp/-/compare/0.10.0...develop
[0.10.0]: https://gitlab.com/smspp/smspp/-/compare/0.9.0...0.10.0
[0.9.0]: https://gitlab.com/smspp/smspp/-/compare/0.8.0...0.9.0
[0.8.0]: https://gitlab.com/smspp/smspp/-/compare/0.7.1...0.8.0
[0.7.1]: https://gitlab.com/smspp/smspp/-/compare/0.7.0...0.7.1
[0.7.0]: https://gitlab.com/smspp/smspp/-/compare/0.6.0...0.7.0
[0.6.0]: https://gitlab.com/smspp/smspp/-/compare/0.5.2...0.6.0
[0.5.2]: https://gitlab.com/smspp/smspp/-/compare/0.5.1...0.5.2
[0.5.1]: https://gitlab.com/smspp/smspp/-/compare/0.5.0...0.5.1
[0.5.0]: https://gitlab.com/smspp/smspp/-/compare/0.4.0...0.5.0
[0.4.0]: https://gitlab.com/smspp/smspp/-/compare/0.3.2...0.4.0
[0.3.2]: https://gitlab.com/smspp/smspp/-/compare/0.3.1...0.3.2
[0.3.1]: https://gitlab.com/smspp/smspp/-/compare/0.3.0...0.3.1
[0.3.0]: https://gitlab.com/smspp/smspp/-/compare/0.2.0...0.3.0
[0.2.0]: https://gitlab.com/smspp/smspp/-/compare/0.1.1...0.2.0
[0.1.1]: https://gitlab.com/smspp/smspp/-/compare/0.1.0...0.1.1
[0.1.0]: https://gitlab.com/smspp/smspp/-/tags/0.1.0
