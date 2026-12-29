# Making Dirt Town mods

Groundwork is not released yet, so nobody can install a mod for it today. These pages explain how it works.

1. **A machine the game can load by itself.** Use the [game's own format](OFFICIAL_MODS.md). It needs no loader. The [checker](../tools/README.md) finds common mistakes.
2. **A change to game files or a site.** Try the [ten-line edit](QUICKSTART.md), then the [packaging examples](MAKING_MODS.md) and the [manifest reference](MOD_FORMAT.md).
3. **New behaviour, as a program (DLL).** Read [`sdk/groundwork.h`](../sdk/groundwork.h): a mod names what it wants, and Groundwork knows where it is. The smallest such mod is [`tests/joins.cpp`](../tests/joins.cpp). veilednet's older way is the [native SDK](CODE_MODS.md).
4. **New behaviour, as a script.** See [extended Luau](LUAU.md).

More: [game files](GAME_FILES.md), [models](MODELS.md), [game versions](GAME_VERSIONS.md), [developer options](MODDER_MODE.md), [inspector](INSPECTOR.md), [hot reload](HOT_RELOAD.md), [how the loader starts](HOW_IT_WORKS.md).

*Rewritten for Groundwork, from veilednet's original (MIT).*
