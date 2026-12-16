Creating a release
==================

This is for maintainers of Quantum vKVM. Releases are built and published by
GitHub Actions: pushing a version tag starts the `Release` workflow.

Quantum vKVM versions start at 4.0.0, so they never clash with InputLeap's
(3.0.3 and earlier, whose tags are also in this repository's history).

Step 1: Bump the version number
-------------------------------

Edit the version in these files:

 - `cmake/Version.cmake` (this is the one the release checks against)
 - `doc/qvkvmc.1`
 - `doc/qvkvms.1`
 - `.github/ISSUE_TEMPLATE/bug_report.yml`
 - `res/io.github.hattdroid.qvkvm.appdata.xml` (add the release, with its date)

The Debian package takes its version from `cmake/Version.cmake` when it is
built, so `dist/debian/changelog` does not need editing.

Commit with the message `Quantum vKVM X.Y.Z`.

Step 2: Push the commit and the tag together
--------------------------------------------

    git tag vX.Y.Z
    git push --atomic fork master vX.Y.Z

Pushed together, the commit is built and tested once, by the `Release`
workflow: `Build tests` sees the tag on it and runs only the FreeBSD build,
which the release doesn't make. Pushed one after the other, everything is
built twice.

The tag must be `v` followed by the version in `cmake/Version.cmake`, or the
release stops before building anything.

Step 3: Check the release
-------------------------

The `Release` workflow (Actions tab) builds these and publishes them as the
release `Quantum vKVM X.Y.Z`:

| File | Required |
| --- | --- |
| `Quantum_vKVM-X.Y.Z-windows-x64.exe`, the Windows installer | yes |
| `Quantum_vKVM-X.Y.Z-windows-x64_portable.zip`, the same programs without installer, kept with all their files in their own folder (see the README) | yes |
| `Quantum_vKVM-X.Y.Z-ubuntu-22.04-x64.deb`, `...-ubuntu-24.04-x64.deb`, `...-debian-12-x64.deb` | yes |
| `Quantum_vKVM-X.Y.Z-ubuntu-26.04-x64.deb`, `...-debian-13-x64.deb` (with Wayland support) | no |
| `Quantum_vKVM-X.Y.Z_UNTESTED-fedora-NN-x64.rpm`, built on the latest Fedora | no |
| `Quantum_vKVM-X.Y.Z_UNTESTED-opensuse-tumbleweed-x64.rpm` | no |
| `Quantum_vKVM-X.Y.Z_UNTESTED-macos-universal.dmg`, unsigned | no |

Every file is named `Quantum_vKVM-<version>[_UNTESTED]-<system>-<arch>`.
Files marked `_UNTESTED` are not currently tested: they are built the same
way but nobody has tried them on a real machine yet. The mark comes right
after the version because GitHub lists a release's files by name, which puts
them after the tested ones. To mark a Debian or Ubuntu package as tested, set
`tested: true` for it in `.github/workflows/release.yml`; for the others,
remove `_UNTESTED` from the file name there.

If a required file fails to build, nothing is published. The others are
published when they build; a failed one shows as a failed job on the run. A
failed build puts its last error lines in an annotation at the top of the run.

The release notes list the files and the changes since the previous tag. Edit
the release on GitHub afterwards to add anything else.

Rebuilding without a new tag
----------------------------

Actions -> Release -> Run workflow builds without pushing a tag:

 - **Tag empty:** builds the chosen branch, keeps the files as downloads on the
   run's page and publishes nothing. Use it for test builds; untick the
   platforms you don't need.
 - **Tag filled in** (e.g. `v4.0.0`): builds that tag and adds the files to its
   release, creating the release if it doesn't exist yet and replacing files
   with the same name. Use it to add a platform that failed, after fixing the
   workflow on `master`. Tick **replace** to rebuild the whole release
   instead: its old files and notes are removed first.

If the fix is in the code rather than the workflow, the tag has to point to
the fixed commit: release it as the next version (X.Y.Z+1).
