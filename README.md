# ⛔ NOT RELEASED YET!

## There is nothing to download or install here.

**Want to play with mods now?** Get veilednet's Dirt Town Mod Loader instead: https://github.com/veilednet/DirtTownModLoader

**What is this?** Groundwork is the ground that mods for Dirt Town stand on: a mod loader, better graphics and a new light, in one. We build it in the open. Dirt Town is not ours, and its makers have nothing to do with Groundwork.

## The three parts

| Part | What it does | How far it is |
| --- | --- | --- |
| **Mod loader** | Loads mods. A mod asks for a thing of the game by its name. If the game changed and one thing is missing, only the part that needs it switches off. | Works in our tests. **Its source is here.** |
| **Graphics** | DLSS (sharp picture from fewer pixels), Ray Reconstruction (cleans up traced light), Reflex (less delay), sharpening, outlines drawn at full size | DLSS, Reflex and sharpening already work when we play. Outlines work, but trees and cab lines still have faults. Ray Reconstruction is in testing. The source follows. |
| **Our light** | Sun, shadows, sky light and bounced light, traced with rays. You will be able to turn it on and off. | In testing, and still too slow. The source follows. |

## What is in this folder

| Folder | What is in it |
| --- | --- |
| `src` | The loader |
| `groundwork/places` | One list for each version of the game: where the loader finds things. [How that works](docs/GAME_VERSIONS.md) |
| `sdk` | What a mod includes. Start with `groundwork.h` |
| `docs`, `examples`, `tools` | [How to make a mod](docs/README.md), two small mods, and scripts for models and game files |
| `tests` | Tests that run without the game |

The program that *makes* the lists is not published yet. So the loader knows the seven versions of the game that are listed here, and no others.

## Build it yourself

For people who write code.

- To build: 64-bit Windows and Visual Studio 2022 or newer (Community is free) with "Desktop development with C++"
  and a Windows SDK. The build uses the x64 compiler.
- To test as well: Python 3.11 or newer, started by the command `python`.

Open a Command Prompt in the top folder of this repository (there are no submodules to fetch) and run:

```bat
build.bat
tests\run.bat
```

The result is `build\v4\version.dll`. It looks for its lists in the folder `groundwork\places` next to the game. This is unfinished work: don't put it into a game you care about.

## Who made it

Groundwork is Ant's project. Most of our code and texts are written by AI, Anthropic's Claude and OpenAI's Codex, which check each other's work, and Ant decides and tests.

The loader is built on **veilednet's Dirt Town Mod Loader 4.1.8** and the work of everyone who helped him. His files stay under the [MIT License](LICENSE). Our own files are under the [Mozilla Public License 2.0](LICENSE-MPL-2.0.txt). [NOTICE.md](NOTICE.md) says which is which.
