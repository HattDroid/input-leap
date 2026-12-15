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

The `Release` workflow (Actions tab) runs the Windows and Linux builds, with
their tests, and then publishes a release named `Quantum vKVM X.Y.Z` with:

 - `QuantumvKVMSetup-X.Y.Z-release.exe`, the Windows installer
 - `qvkvm_X.Y.Z_<distribution>_amd64.deb`, one per Debian/Ubuntu version

The release notes list the changes since the previous tag. Edit the release
on GitHub afterwards to add anything else.

If a build fails, nothing is published. Fix it, then move the tag to the fixed
commit and push it again:

    git tag -f vX.Y.Z
    git push -f fork vX.Y.Z
