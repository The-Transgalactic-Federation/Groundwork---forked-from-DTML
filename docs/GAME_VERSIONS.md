# Game versions and the lists of places

Every update of the game moves things around in its memory. Groundwork has no such address in its code. It reads them from a list, one for each version of the game.

| Build ID in the game's menu | Steam build | List in `groundwork/places` |
| --- | --- | --- |
| `d92831bb5c11` | 27700264 | `6B306143020B000001E80915.txt` |
| `b9b1e6c63227` | 27678834 | `6B2EE8300223500002000455.txt` |
| `778e4f870e24` | 27634278 | `6B2C327F0224F00002021F6D.txt` |
| `c0b48cb517ec` | 27601761 | `6B2A9DE60222700001FF9177.txt` |
| `8bc760ee0dcf` | 27535554 | `6B26DA3E02305000020D6472.txt` |
| `6b14b4017d86` | 27489676 | `6B247B8102301000020D40B9.txt` |
| `a6b08be93651` | 27427751 | `6B21D6D7022E9000020B7B75.txt` |

On any other version the loader steps back: it changes nothing, and the game starts as if there were no loader. `mods/modloader.log` then says `mods wait for this game version`.

`terrain.water` is off on the two oldest versions, as in veilednet's loader.

## What a list looks like

The loader looks for `groundwork\places\<mark>.txt` next to the game. The mark is made of three numbers in the header of the game's program: its time stamp, size and checksum.

```text
places 1 <mark> <build ID> <Steam build>
ground.at func <value> <address> <checksum>
water.map off
end 291
```

- A row is a name, its kind (`func`, `code`, `data` or `field`), the value, the address of the code that shows it, and a checksum.
- The checksum covers the row and 32 bytes of the game at that address. A row that does not fit the game is refused.
- `off` means that this version has no such place. The part of the loader that needs it switches off, with one line in the log.
- Lines end with a bare line feed, or the list is refused.

A list has only what the loader itself asks for. The program that makes the lists is not published yet.

## For mods

A mod built on `sdk/groundwork.h` needs no address and no game version. A mod that uses its own addresses must name the versions it was made for: `game = ["d92831bb5c11"]` in its `mod.toml`. On other versions it is skipped.

*Rewritten for Groundwork, from veilednet's original (MIT).*
