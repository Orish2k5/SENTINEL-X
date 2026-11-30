# Apply CubeIDE bring-up add-on to SENTINEL-X

1. Check out a feature branch created from `develop`, not `main`.
2. Run `apply_to_repo.ps1 -RepositoryPath <absolute-path-to-repo>`.
3. Review `git diff -- firmware/stm32`.
4. Run the existing `firmware/stm32/tests/run_host_tests.ps1` after v0.2 has been applied.
5. Run `scripts/check_runtime_syntax.sh` from this add-on before/after applying (it checks the new wrapper against mock declarations only).
6. Open the repository with STM32CubeMX/CubeIDE and follow `CUBEMX_PERIPHERAL_CONFIG.md`.

The script only adds `sx_runtime.h/.c` and documentation/snippet files. It does not overwrite CubeMX-generated files, `.ioc`, existing source files or shared protocol headers.
