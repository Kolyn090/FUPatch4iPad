# MHnet

> ⚠️ **Experimental Software Warning**
>
> This project is heavily AI-assisted, which has allowed me to make progress much faster than I could have on my own. However, there may still be unknown bugs and risks.
>
> I have been making every effort to ensure the safety of both MHnet users and existing PPSSPP players.
>
> **Please use this patch at your own risk and always back up your save files. I am not responsible for any damage or data loss caused by using this patch.**

MHnet is a patcher for **Monster Hunter Freedom Unite on iOS**, originally based on [Fairuzzzzz's FUPatch](https://github.com/Fairuzzzzz/FUPatch).

This project focuses on two main objectives:

1. Improving the user interface and touch controls for newer iOS devices, particularly iPads.
2. Developing a cross-platform multiplayer compatibility layer that allows native iOS players to play online with **PPSSPP players**.

## Current Project Status

⚠️ MHnet is still under experimental development.

All new UI modifications have been developed and tested primarily on the **iPad Air 11-inch (M2)**. The iPhone-specific patches remain unchanged from the original FUPatch.

The detailed multiplayer documentation and implementation are intentionally kept private at this stage. This is a precaution intended to reduce the opportunities for malicious modifications while multiplayer compatibility and security are still being evaluated.

## UI Changes

One of the biggest differences between MHnet and the original FUPatch is the amount of work dedicated to UI modification.

I have successfully modified the positioning, scaling, and alignment of several native in-game UI components. Future development will also explore changing UI text and repurposing existing UI components to provide better functionality.

The following changes can be observed using the iPad Air 11-inch (M2) patch:

1. [Repositioned the hamburger, chat, and shell/bottle buttons to the edge of the screen and increased their size to 150%.](assets/ui-1.jpg)
2. [Adjusted the height and vertical position of the bottom option buttons to align them with the edge of the screen.](assets/ui-2.jpg)
3. [Fixed the alignment of the large monster targeting cursor and related UI elements.](assets/ui-3.PNG)
4. [Fixed the floating interaction indicators so that they remain horizontally centered above the hunter.](assets/ui-4.jpg)

## Multiplayer

MHnet multiplayer compatibility is currently under active development and is **not yet publicly available**.

There are still several important compatibility and security tests to complete before release. I do not want this project to negatively affect the existing PPSSPP multiplayer community.

Protecting the save files, game stability, and gameplay experience of both iOS and PPSSPP players is my highest priority.

### Development Progress

| Feature | Status |
|---|---|
| PRO Ad Hoc server connectivity | Initial testing successful |
| Cross-platform gathering hall entry | Tested successfully |
| Hunter discovery and visibility | Tested successfully |
| Gathering hall synchronization | Tested successfully |
| Gathering hall notifications | Tested successfully |
| Quest advertisement and discovery | Tested successfully |
| Quest details synchronization | Tested successfully |
| Cross-platform quest acceptance | Tested successfully |
| Hunter quest-state synchronization | Tested successfully |
| In-quest multiplayer synchronization | Initial testing successful |
| Cross-platform quest completion | Tested successfully |
| Item exchange | Tested successfully |
| Guild Card exchange | Tested successfully |
| Felyne exchange | Tested successfully |
| Supply box synchronization | Tested successfully |
| Ballista ownership synchronization | Tested successfully |
| Treasure hunt flag synchronization | Pending |
| Original-game packet capture | Under active development |
| Cross-platform packet translation fidelity | Under active verification |
| PSP save data integrity | Initial verification successful |
| iOS save data integrity | Pending verification |
| Internet multiplayer compatibility | Pending broader testing |
| Public multiplayer release | Pending |

Most multiplayer features have been tested in a controlled private-network environment. Current development prioritizes packet translation accuracy and save data integrity before public distribution.

Successful preliminary tests do not necessarily indicate complete compatibility or long-term stability.

### Multiplayer Safety

Before making multiplayer publicly available, I intend to conduct further testing focused on:

- Cross-platform data compatibility.
- Game stability during multiplayer sessions.
- Safe handling of unexpected or incompatible network data.
- Protection against unintended modifications to player data.
- Compatibility with the existing PPSSPP multiplayer environment.

There is currently no announced multiplayer release date.

## Getting Started

1. Prepare an original, decrypted **MHFU 1.00.11 IPA**.
2. Open the MHnet Patcher.
3. Select your device profile.
4. Patch and download the IPA.
5. Install the patched IPA using your preferred sideloading tool.

A desktop Chromium-based browser is recommended.

**All browser patching is performed locally on your device. Your IPA is never uploaded to a server.**

Always back up your existing save files before installing or updating a patched version of the game.

## Credits

- **Capcom** — Original game and assets.
- **[Fairuzzzzz](https://github.com/Fairuzzzzz/FUPatch)** — Original FUPatch project, which provided the foundation for MHnet.

## Disclaimer

MHnet is an unofficial, independent project and is not affiliated with, sponsored by, or endorsed by Capcom.

MHnet does not distribute the original game or its assets. Users must provide their own copy of the game.

All rights to the original game and its assets belong to their respective copyright holders.
