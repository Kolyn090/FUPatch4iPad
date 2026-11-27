# PPSSPP Source Reference

Repository: https://github.com/hrydgard/ppsspp

Commit: 454387f4a924164475cdc289d389fe8e4373039f

Purpose: MHFU multiplayer interoperability research.

Downloaded files retain their original upstream paths,
copyright notices and applicable licenses.

These files are initially provided as research references
and are not integrated into the MHPatch production build.

## Stage 2 legacy P2P dependency import

With explicit user approval, 17 additional source/header files and the aemu_postoffice license were imported. PPSSPP revision remains `454387f4a924164475cdc289d389fe8e4373039f`. Its `ext/aemu_postoffice` gitlink identifies `https://github.com/Kethen/aemu_postoffice.git` at revision `5605688fa5b5c8d44934b726a01e0a4cb938bb50`. The table records Git blob IDs, independently checked against local `blob <length>\0<contents>` hashes. The original seven imports also match the pinned PPSSPP blob IDs. Imported bytes and per-file notices are preserved.

| Imported path relative to this directory | Git blob SHA-1 |
|---|---|
| `Core/HLE/AdhocTransport.h` | `b0dff221ce315639832157c1c57f4676a7e63a02` |
| `Core/HLE/AdhocTransportP2P.cpp` | `8a3de1676678188289caa786dd359e1f30f8259c` |
| `Core/HLE/NetAdhocCommon.h` | `263af722169fd24b90fe6947f52c131f2e848cad` |
| `Core/HLE/NetAdhocCommon.cpp` | `242735a3c6fe570f0b417bbaa48ad2a2993cc317` |
| `Core/HLE/sceNet.cpp` | `3eccae007e0bfbee56d696edc8b06eaef92cf89a` |
| `Core/HLE/sceNet.h` | `12ad74485400c1e62f194e4e21cda49c67ab7811` |
| `Core/HLE/ErrorCodes.h` | `d4aa6021ae485714d93fbae6ee8f6375ee5f8bde` |
| `Core/HLE/sceNetAdhocMatching.h` | `f5270ea8db8716c4f0c66d99239fa0f0760ff941` |
| `Common/Net/SocketCompat.h` | `a681495837eea45eef3fdcc08c31da2991dd9691` |
| `ext/aemu_postoffice/adhocctl/client/adhocctl.c` | `ad3fb29883021c343e4af0e11a1e8be2aa1b3d4e` |
| `ext/aemu_postoffice/adhocctl/client/adhocctl.h` | `4e25605795e300035303559932daf555ed212402` |
| `ext/aemu_postoffice/adhocctl/client/adhocctl_mem.c` | `cac123159eab53f5e92f3e689b039efe847cdd94` |
| `ext/aemu_postoffice/adhocctl/client/adhocctl_mem.h` | `3a6de806bd19387b062324aea3d54826473d9fb8` |
| `ext/aemu_postoffice/adhocctl/packets_v1.h` | `8b4029439688e6dffa417539e0cfb6de70440d06` |
| `ext/aemu_postoffice/adhocctl/pspstructs.h` | `a7a87c54d1ef2381a8587b40de16e4e58ff46409` |
| `ext/aemu_postoffice/client/sock_impl.h` | `33e74732748bd42545974d076d9ffd01fef1a681` |
| `ext/aemu_postoffice/client/sock_impl_linux.c` | `c1071a2cba8d170b10e108109a98de3ac9f6c931` |
| `ext/aemu_postoffice/LICENSE` | `94a9ed024d3859793618152ea559a168bbcbb5e2` |

Two further headers were imported with separate explicit approval to resolve shared socket/error constants. The total Stage 2 import is 20 files (19 source/header files plus the submodule license).

| Additional path | Git blob SHA-1 |
|---|---|
| `ext/aemu_postoffice/client/postoffice_client.h` | `bd828ba7f39258b6acaed43d08ed142df458ddc1` |
| `Core/HLE/NetInetConstants.h` | `84510dae26d6be044e7c4fd97172027ce709f588` |
