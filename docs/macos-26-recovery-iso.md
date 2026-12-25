# macOS 26 Tahoe Recovery ISO

DarwinOS provides a separate, manually triggered GitHub Actions workflow for creating a Tahoe Recovery ISO.

## Build

1. Open the repository's **Actions** tab.
2. Select **Build macOS 26 Tahoe Recovery ISO**.
3. Select **Run workflow**.
4. Wait for the job to finish, then open the run's **Artifacts** section.
5. Download `macOS-Tahoe-26-Recovery-ISO` and extract the ISO and SHA-256 file.

The workflow runs on a GitHub-hosted macOS 26 runner. It downloads Apple's Tahoe Recovery image using the OpenCore `macrecovery.py` utility, creates a hybrid HFS/UDF ISO, calculates its SHA-256 checksum, and uploads both files as an artifact retained for 15 days.

## Important distinction

This is **Recovery media**, not a full offline macOS installer. The VM needs working network access during Recovery so Apple's installer can be downloaded. The ISO is intended to be attached as a virtual CD/DVD; DarwinOS still needs its separate OpenCore boot media.

The workflow is deliberately separate from the Windows application build. Running it does not trigger or change the Windows build pipeline.

A successful artifact build only confirms that the Recovery image was downloaded and packaged. It does not prove that OpenCore or macOS boots successfully in DarwinOS.
