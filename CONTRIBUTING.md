# Contributing to Morrowind for PSP

Bug reports, synthetic test cases, OpenMW compatibility fixes, and PSP hardware measurements are welcome. For a bug report, include the project revision, PSP model or PPSSPP version, steps to reproduce, and the expected and observed behavior. Open an issue before starting work that changes a major subsystem so the approach can be discussed.

## Develop and test

- Follow the [build and setup guide](README.md#build-and-development) to install PSPSDK, check out the pinned OpenMW revision, and configure your local Morrowind install if needed.
- Check the pinned OpenMW source before implementing engine behavior. Follow the [OpenMW reuse policy](docs/OPENMW_REUSE.md) and preserve upstream license and attribution notices.
- Keep PSP SDK calls in `src/platform/psp/` and portable logic in `src/components/`. Add a host check for a new portable parser or rule module. Use synthetic fixtures.
- Run the host checks below. For PSP-specific changes, also run `make` and test in PPSSPP. Test on a PSP 2000 or 3000 when available, and identify which environment you used.

```sh
for check in tests/check_*.sh; do
    bash "$check" || exit 1
done
```

## Open a pull request

1. Fork the repository on GitHub and clone your fork. With the upstream `main` branch as your starting point, create a branch such as `fix/cell-loading`.
2. Commit focused changes with a short imperative subject, such as `Fix cell loading`. Review the staged files with `git diff --cached --stat` and `git diff --cached` before committing.
3. Push your branch with `git push -u origin fix/cell-loading`, substituting your branch name.
4. On GitHub, open a pull request from your fork's branch against the upstream `main` branch. Describe the change, link the issue if there is one, and list the build, host, emulator, or hardware checks you ran. For visible changes, attach screenshots using synthetic fixtures or other assets you have permission to share.

Keep retail game files, converted data, local configuration, logs containing private paths, and built packages out of commits and PR attachments.
