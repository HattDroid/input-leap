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

The Debian package takes its version from `cmake/Version.cmake` when it is
built, so `dist/debian/changelog` does not need editing.

Commit with the message `Quantum vKVM X.Y.Z` and push it.

Step 2: Push the tag
--------------------

    git tag vX.Y.Z
    git push fork vX.Y.Z

The tag must be `v` followed by the version in `cmake/Version.cmake`, or the
release stops before building anything.

Step 3: Check the release
-------------------------

The `Release` workflow (Actions tab) builds these and publishes them as the
release `Quantum vKVM X.Y.Z`:

| File | Required |
| --- | --- |
| `QuantumvKVMSetup-X.Y.Z-release.exe`, the Windows installer | yes |
| `QuantumvKVM-X.Y.Z-windows-x64.zip`, the same without installer | yes |
| `qvkvm_X.Y.Z_ubuntu-22-04_amd64.deb`, `..._ubuntu-24-04_...`, `..._debian-12_...` | yes |
| `qvkvm_X.Y.Z_ubuntu-26-04_amd64.deb`, `..._debian-13_...` (with Wayland support) | no |
| `qvkvm-X.Y.Z-fedoraNN.x86_64.rpm`, built on the latest Fedora | no |
| `qvkvm-X.Y.Z-opensuse-tumbleweed.x86_64.rpm` | no |
| `QuantumvKVM-X.Y.Z-macos-universal.dmg`, untested and unsigned | no |

Every file except the Windows installer and zip and the Ubuntu 22.04, 24.04
and 26.04 packages ends in `_UNTESTED` and is listed after the tested ones (e.g. `qvkvm_X.Y.Z_debian-12_amd64_UNTESTED.deb`): it is built the
same way but nobody has tried it on a real machine yet. To mark a Debian or
Ubuntu package as tested, set `tested: true` for it in
`.github/workflows/release.yml`; for the others, remove `_UNTESTED` from
the file name there.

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
   workflow on `master`.

If the fix is in the code rather than the workflow, the tag has to point to
the fixed commit: release it as the next version (X.Y.Z+1).
