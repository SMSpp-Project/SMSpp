# test

Unit tests for the core SMS++ library. Each test is registered as a separate
`ctest` target and exercises one of the core abstractions in isolation:

- `ClassFactory_test` checks the class factories used to construct `Block`,
  `Configuration`, `Solver`, `Solution` and `State` objects by name: each
  name is found, gives an object of the class asked for and of the same
  `classname()`, and a name that is not there throws.
- `Configuration_unit_test` covers `SimpleConfiguration`, `ComputeConfig`
  and the meta-configuration with their differential override, `BlockConfig`
  and `OCRBlockConfig`, and `BlockSolverConfig`: read from text, written and
  read back in netCDF, cloned, got from a `Block` and applied to another,
  and cleared; and,
  compared field by field, the pairs and the nested `SimpleConfiguration`,
  the meta-configuration with the `*file.txt` and `*file.txt +` entries,
  the `ComputeConfig` applied to a `ThinComputeInterface`, the ten slots of
  a `BlockConfig` and what its `print()` writes, the `:BlockConfig` with
  the handlers of the Objective, of the Constraint and of the sub-Block,
  and `RBlockSolverConfig`.
- `AbstractBlock_test` covers `Block` and `AbstractBlock`: the groups it
  registers, the LP, MPS and certificate writers, the netCDF round trip of
  an empty `Block`, of dynamic groups, of `OneVarConstraint`, of nested
  `Block` and of an `Objective` that is not linear (which is refused),
  `set_objective()` replacing an `Objective`, `mirror()` of an empty
  `Block`, `read_lp()` on an empty model, on constants and bounds at the
  edges of the format and on malformed input, and the edges of adding and
  removing dynamic `Variable` and `Constraint` (empty, reversed and
  out-of-range `Range`, empty and unordered `Subset`, adding nothing,
  removing everything, lists in the cells of a vector) with the
  `BlockModAdd` and `BlockModRmv*` each of them issues.
- `BlockLock_test` covers `lock()` and `read_lock()` of a `Block` taken by
  turns from two threads: made from the thread of the former owner while a
  new owner has taken the `Block` but is still locking its sub-`Block`, they
  wait for it rather than fail.
- `Concurrency_test` covers what more threads share, ordered by
  `std::latch`: the scoped lock of the list of a `FakeSolver`, given back
  when an exception leaves its scope; `Solver::mods_after()`, which gives
  all the queue when an `NBModification` has cleared it after the mark;
  the prefixes of the file names, set by a thread while another reads them;
  the `Solver`s registered with a `Block`, and whether anyone listens to
  it, changed by a thread while another issues `Modification`s of a son.
- `ColVariable_test` covers `Variable` and `ColVariable`.
- `ReducedCost_test` covers `reduced_cost()`, on dual values written by hand
  from a known optimal dual solution: a linear program, as a minimization
  and as a maximization, where a bound of a type, an explicit bound and a
  row are active, a nested `Block` with weights, a `DQuadFunction` in the
  `Objective` and in a row, and the cases that are refused.
- `Constraint_unit_test` covers `FRowConstraint` with a `LinearFunction`,
  with the value of a row of every sense, the `RowConstraintMod` and
  `FRowConstraintMod` it issues and the registration in the `Variable` of its
  `Function`, and the `OneVarConstraint` family, with the sides each of them
  fixes and the setters it refuses.
- `ConeConstraint_unit_test` covers `ConeConstraint` and its four cones of
  vectors: the affine map, the violation and the cut of each cone (also
  where a direct formula would overflow), the `ConeConstraintMod` each
  setter issues, the registration in the `Variable`, the dual of
  `VectorConeConstraint` and the groups of cones of a `Block`.
- `LinearConstraint_unit_test` covers `LinearConstraint`, whose header no
  file of the library includes, so that the test is also what compiles it.
- `Function_test` covers the `Function` interface.
- `LinearFunction_test` covers `LinearFunction`: its value and
  linearization, the changes of its Variable and coefficients, and the
  `Modification` it issues from an `FRowConstraint` or an `FRealObjective`
  of a `Block`.
- `DQuadFunction_test` covers `DQuadFunction`: its value, linearization and
  Hessian, the changes of its coefficients and of its `Variable` by `Range`
  and by `Subset`, at their edges, and the `Modification` each of them
  issues.
- `QuadFunction_test` covers `QuadFunction` and `DQuadFunction`, the latter
  both on its own and as the diagonal part of the former: value, gradient,
  Hessian, convexity, the changes of the coefficients and the `Modification`
  they issue.
- `C05SumFunction_test` covers `C05SumFunction`: the translation of the
  `Modification` of its members into its own, its value and linearization
  as the sums of those of the members, and the global pools of the members
  shared with somebody else and with another group.
- `AbstractPath_test` covers `AbstractPath`, and in particular its edges:
  empty ranges and subsets on the last node, indices out of range, paths to
  `OneVarConstraint`, paths after a dynamic removal and an empty vector of
  paths through netCDF.
- `PolyhedralFunction_unit_test` covers `PolyhedralFunction`, i.e., its
  value and linearizations, the Modification each of its mutators issues,
  its `State` and its netCDF format, and the primal and dual abstract
  representations of a `PolyhedralFunctionBlock` kept in step with it; and
  the edges of every method taking a `Range` or a `Subset`, the degenerate
  functions with no row or no `Variable`, the vertical rows, the names of
  the global pool, which follow the rows and the `State` puts back, and the
  netCDF round trip of the vertical flags.
- `MasterProblemBlock_unit_test` covers the `Objective` of the primal master
  problem of a `MasterProblemBlock`, which has the right coefficients after
  each change of the data, for each stabilization and form, and whose value
  is that of the stabilized model plus `get_objective_shift()`; and the
  stability centre and t changed together, which gives the same master as
  one after the other, writing each coefficient once.
- `MasterProblemBlockSolution_unit_test` covers the `Solution` of a
  `MasterProblemBlock` in both forms, with easy components that are in the
  master as they are or through a copy: all that the master gives is again
  what it was once a saved solution is written back, also out of a clone, a
  sum or a netCDF file, for each type of `Configuration`, and one component
  at a time. With the name of a `Solver` as argument the solutions are those
  it finds rather than arbitrary ones.
- `PolyhedralFunctionBlock_unit_test` covers the size variable of a
  `PolyhedralFunctionBlock`, given before or after its abstract
  representation exists and kept in step by a change of the global scale,
  and the deletion of the rows of its dual representation, i.e., of its
  columns: the removal of their coefficients row by row is left out of the
  `VariableGroupMod` only if all the `Solver` reading the deletion of
  `Variable` declare `Modification::eVariableOp`, and the model is the same
  either way.
- `Group_test` covers the groups of `Variable` and `Constraint` of a `Block`,
  and the two consumers that copy them, the `Solution` and the abstract copy
  of a `Block`; also grids of rank 3 and with a zero extent, indices and
  names after a dynamic removal, groups asked for out of range and walks of
  empty groups.
- `Modification_test` covers the `Modification` issued by the modifying
  methods of `ColVariable`, `FRowConstraint`, the `OneVarConstraint` family,
  `FRealObjective`, `LinearFunction` and the dynamic `Variable` and
  `Constraint` of a `Block`: whether the change is done and what is issued
  under each value of the `ModParam`, with or without a `Solver` listening
  and on a channel, and the type and content of the `Modification`; and that
  under eDryRun the modifying methods of those classes and of
  `DQuadFunction`, `QuadFunction`, `PolyhedralFunction`, `LagBFunction`,
  `BendersBFunction` and `C05SumFunction` change nothing and issue nothing,
  and that `Solution::follow_sides()` of the base class moves nothing.
- `BlockModification_unit_test` covers the Modification a `Block` issues when
  dynamic `Variable` and `Constraint` are added and removed, the parameter
  that says if, how and where a Modification is issued, the channels that
  pack them into a `GroupModification`, and the way they reach the `Solver`
  of the `Block` and of its ancestors.
- `Objective_unit_test` covers `Objective` and `FRealObjective`: the change
  of sense, the replacement of the `Function`, the Modification of the
  `Function` reaching the `Solver`, and the removal of its `Variable`.
- `Solution_test` covers what a `Solution` does when the dynamic
  `RowConstraint` of the `Block` it was read from are removed, i.e., the dual
  values it has to drop for whoever holds a dual solution to see whether what
  is left of it is still feasible; and the netCDF round trip of
  `RowConstraintSolution` and `ColRowSolution`, `clone()`, `scale()`,
  `sum()`, `is_direction()` through all of them, the refusal to be written
  into a `Block` of another shape, and the factory.
- `LagBFunction_unit_test` covers `LagBFunction` over a box inner Block
  solved by `BoxSolver`: an empty Lagrangian term, the term removed all at
  once and given again, the Modification these changes issue, the value and
  the linearizations against their closed form (on the kinks too), and the
  copy of the global pool a State holds; and the by-column representation
  of the Lagrangian term that the Lagrangian costs are computed from, as
  `get_A_by_col()` gives it, when the Lagrangian pairs are set (once or
  twice), added and removed (all of them, a `Range`, a `Subset`, a single
  one), and on the edge cases of those methods; `intPushCostToOwner`
  changed after `compute()` on an inner Block with a sub-Block, the
  parameters of the inner Solver reaching a new one, the cutoffs and the
  accuracy after a NaN, and the global pool that follows a change of the
  sides with `intPoolSides` 1, read from `LagBFCfg-sides.txt` (the entries
  moved and recomputed, the dual values of the inner Block kept, the
  Modification issued), against `intPoolSides` 0.
- `BendersBFunction_unit_test` covers `BendersBFunction` and `BendersBlock`:
  the rows added, modified and deleted with the Modification they issue, the
  small entries of the matrix set to 0 by `dblAZeroAbs` and `dblAZeroRel`,
  the sides written by `compute()` over a box inner Block solved by
  `BoxSolver`, the serialization with the matrix in dense and sparse
  form, and `compute( false )`, which solves the sub-Block again only when a
  parameter of its Solver or the sub-Block has changed; a Solver of the
  sub-Block that leaves dual values unwritten, which gives `kError`; the
  parameters of the Solver of the sub-Block given before it is there, by
  name and by index, kept when `intSolverIndex` changes and set after the
  `BlockSolverConfig` of a `ComputeConfig` (read from `BBFCfg-Box.txt`,
  with `BoxBSCfg.txt`); the log of `set_inner_log()`, which reaches a
  Solver registered later and a new one; and a changed constant of the
  Objective of the sub-Block, which moves the global pool by its exact
  shift.
- `BranchingRule_unit_test` covers the components of `BranchingRule.h`
  against values computed by hand: the features of the candidates, the
  product score of strong branching (ties, empty children, both senses, its
  CSV), the perceptron read from a file, the pseudocosts with the estimates
  they give and their learned priors, and the files that are not a model.
- `Misc_unit_test` covers `GlobalInformation`, `SimpleDataMapping`, `Change`
  and `GroupChange`, `BoxSolver` (box LPs and QPs in both senses, empty
  boxes, unbounded directions, dual values), `UpdateSolver`, `R3BSolver`
  (on a mirror solved by `BoxSolver`, also made while another thread, or
  another entity of this one, holds the `Block`, and on the LP dual of an
  `AbstractBlock`, read from `R3BSCfg-dual.txt`, whose primal solution comes
  back with `intR3BDualSol`), and what the base `Solver` does by itself:
  registration, the queue of Modification and the tables of the
  parameters; it also checks that every `set_par()` and `get_*_par()`, by
  index and by name, is there on the static type of each class of the core
  that redefines some of them, and that a double reaches the version of the
  double, and `intPoolSides` of `LagBFunction` by index and by name.
- `NetCDF_test` covers the round trips through the netCDF format of the rows,
  the bounds and the `FRealObjective` of an `AbstractBlock`, of the
  `PolyhedralFunctionBlock`, of the `BendersBFunction` with its sub-Block and
  of the `LagBFunction` with its inner Block and its Lagrangian term, the
  empty cases included, the LP files `read_lp()` has to refuse, and those of
  the `State` of the `PolyhedralFunction`, of the `BendersBFunction` and of
  the `LagBFunction`, both the one of `get_State()` and the one written by
  `serialize_State()`; and the round trip of a `Block` with nested `Block`
  through the image of a netCDF file in memory (`NcMemFile`), against the
  one through a file on disk, before and after its data are changed, with
  several `Block` in one image and with what is not an image.
- `PluginBuildDir_test` puts in the directory of the plugins of a build tree
  a table that names a class with a plugin that does not exist, and checks
  that `SMSpp_load_plugin()` reads it in a program of the build tree, not
  in the same program built against the core installed out of the tree (as
  a package recipe does), and again in the one built against a core
  installed as INSTALL.sh does, with the tree in the prefix, unless anyone
  may write in that directory [see `SMSFactory.h`].
- `PluginFactories_test` puts in a directory of `SMSpp_PLUGIN_PATH` a
  plugin that registers one class in each of the factories of
  `Configuration`, `Solution`, `Change` and `State`, and one in a factory of
  its own made with the same macros, as those of the modules, with the table
  that the build writes for it, and checks that the table names the five
  classes,
  that a program not linked to the plugin constructs them by name, that it
  does not without the directory, and that the first directory whose tables
  name a class gives its plugin, so that a table that names the classes
  with a plugin that does not exist makes the factories throw
  `std::runtime_error` if it comes first and is passed over if it comes
  after; also that the table begins with the line `@core` of its core, and
  that a table of another version or build of the core makes the factories
  throw, while one whose core is not known, or with no such line, is read
  [see `SMSFactory.h`].
- `ClassMap_test` puts in a directory of `SMSpp_PLUGIN_PATH` a map of
  classes of modules that are not there, and checks the line that
  `SMSpp_resolve_class()` writes when a program of the build tree asks for
  them (as a `Block`, as a `Solver`, in a netCDF file and twice): for a
  module that is not built, for a target that a built module lacks (also in
  the installation of INSTALL.sh, by the row `install+externals`), and
  under the channels apt, vcpkg, conda, Homebrew, Nix, xmake and one with no
  row, for a module with and without packages; a class that the map has
  not, and `has_Solver()`, write nothing [see `SMSFactory.h`].
- `Runner_test` runs itself by `SMSppRunner` and checks the exit code, the
  two outputs merged, the environment given, the null device as the input,
  the timeout and the stop of a command that sleeps or that writes without
  pause, a program that is not there and an exception of the function of
  the output; `RunnerPosix_test`, under POSIX, that a descriptor of the
  program does not reach the command, that a process left behind in its
  group does not hold the runner, and the signal that ends a command, also
  with `SMSpp_RUNNER_CLOSE` 1 and 2 [see `details/SMSppRunner.h`].

These are built and run through CMake / ctest, or built by `make` here
(`makefile` for those made of a `tests_*.cpp`, `makefile-Module` for
`Module_test`, `ClassFactory/makefile` for the test of the factories; the
two that are scripts of CMake are not); all of them passing is a good sign
that no regressions have been introduced in the SMS++ core. A test is named
`<Component>_unit_test` rather than `<Component>_test` where the tests
repository has a battery of tests with the latter name (e.g.,
`LagBFunction_test`, `PolyhedralFunction_test` and
`PolyhedralFunctionBlock_test`), so that the two executables do not clash in
a build of the whole project.

The checks of a test are `assert()`, and they hold in every build type, the
Release one included: each test includes `TestAssert.h` after every header of
the library, which undefines NDEBUG for the test alone while the library
headers are read as the library was compiled.


## Authors

- **Donato Meoli**  
  Dipartimento di Informatica  
  Università di Pisa

- **Niccolò Iardella**  
  Dipartimento di Informatica  
  Università di Pisa

- **Rafael Durbano Lobato**  
  Dipartimento di Informatica  
  Università di Pisa

- **Wim van Ackooij**  
  EDF Lab Paris-Saclay


## License

This code is provided free of charge under the [GNU Lesser General Public
License version 3.0](https://opensource.org/licenses/lgpl-3.0.html),
see the [LICENSE](../LICENSE) file for details.
