# Third-Party Notices

## PPSSPP

- Upstream repository: https://github.com/hrydgard/ppsspp
- Authors: Henrik Rydgård and PPSSPP contributors.
- Original PRO Online implementation: Coldbird and respective contributors.
- License: GNU General Public License, version 2 or later, subject to individual source-file notices.
- Upstream revision: Recorded in `multiplayer/references/ppsspp/UPSTREAM.md`.

Selected networking source files are included for research into multiplayer interoperability between Monster Hunter Freedom Unite for iOS and PPSSPP.

Original copyright and license notices are retained.

MHPatch is an independent project and is not affiliated with or endorsed by the PPSSPP developers or Capcom.

## aemu_postoffice research subset

The Stage 2 PPSSPP networking references include selected control-client and socket support files from [Kethen/aemu_postoffice](https://github.com/Kethen/aemu_postoffice), pinned through PPSSPP's submodule gitlink to `5605688fa5b5c8d44934b726a01e0a4cb938bb50`. Original upstream paths and notices are retained under `multiplayer/references/ppsspp/ext/aemu_postoffice/`. The [license text](multiplayer/references/ppsspp/ext/aemu_postoffice/LICENSE) is GPL v3. Client C files/headers carry `GPL-3.0-only` SPDX notices, while the imported PRO ONLINE packet/PSP structure headers state GPL v3 or later. Refer to each file's notice. These files are research references.
