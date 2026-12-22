# Mods

The launcher's Mods screen lets a mod replace or add game files without touching the game's own folders.

## How it works

`deltasquad.exe -MODS=A;B` puts the folders `game\Mods\A` and `game\Mods\B` in front of every package search path
(`appApplyMods`, `src/Core/Src/UnMisc.cpp`). The engine uses the first package it finds with a given name, so:

- a mod file with the same name as an original is used instead of it;
- a mod file with a new name is simply found (new maps appear in the map lists);
- the first mod in `-MODS=` wins over the later ones, and every mod wins over the game's own files;
- nothing in the game's own folders is read differently, written or deleted, so removing a mod from the list restores the game.

Each path `..\Textures\*.utx` of the game's ini becomes `..\Mods\<Name>\Textures\*.utx`, and a path in System itself
(`*.u`) becomes `..\Mods\<Name>\System\*.u`.

## Making a mod

A mod is a folder laid out like the game's own folders, holding only the files it changes or adds:

```
MyMod\
    mod.ini                  (optional)
    Textures\Weapons.utx     (replaces the game's Weapons.utx)
    StaticMeshes\Cave.usx
    Animations\Troopers.ukx
    Maps\NewLevel.ctm
    System\MyScripts.u
```

`mod.ini` is optional and only sets what the launcher shows:

```
[Mod]
Name=My Mod
Description=One or two lines about it.
```

The folder name is kept to letters, digits and `_ - .` (the launcher renames others), since it travels on the command line.

## Installing

Drop a mod folder or a `.zip` on the launcher window, or put the folder in `game\Mods` by hand. A folder or zip that holds the
mod inside one extra folder is accepted too. A zip needs Windows 10 or later (it is unpacked with the system's `tar`).
Tick a mod to use it; the arrows change its priority. The ticks and the order are kept in `game\Mods\mods.ini`.

To remove a mod, delete its folder in `game\Mods`.

## Loose textures

A mod can replace the pixels of a texture with an image file, without shipping a package. This is for very large textures: make
the map in the editor with a small stand-in texture of the same name and shape, then put the real image next to it.

```
MyMod\
    Textures\ArenaTextures\General\Floor01.tga      (or .dds)
```

The folders are the texture's full name: package, then each group, then the texture (`ArenaTextures.General.Floor01`). The
texture can come from the game or from a mod's package.

- The image is the texture's new pixels, and the engine makes the mips. Everything else stays as the package has it: the
  masked and alpha flags, filtering, tiling, and the size the texture is laid out by, so the stand-in only has to be right in
  those. A BSP surface or mesh looks the same, only sharper.
- The image has the same shape as the stand-in (a 256x256 stand-in can take 256x256, 1024x1024 or 4096x4096) and its sides are
  powers of two, up to 16384.
- `.tga` is 24 or 32 bit. `.dds` is DXT1/BC1, DXT3/BC2, DXT5/BC3, BC7, unsigned BC6H (`BC6H_UF16`), or plain 8 bit channels.
  If both a `.tga` and a `.dds` of the name exist, the `.tga` is used.
- A block compressed DDS (BC1 to BC3, BC6H, BC7) goes to the graphics card as it is, with the mips that are in the file. This
  keeps the memory small (BC7 is a quarter of the size of plain pixels) but it means the file needs its own mips: BC6H and BC7
  cannot be remade from pixels without an encoder, so a BC6H or BC7 file without all its mips is left out (export with
  "generate mipmaps"). A BC1 to BC3 file without all its mips is decoded and its mips are made. Signed BC6H, BC4 and BC5 are not read.
  The sRGB versions of BC1 to BC7 are read as their plain ones: the engine does no gamma conversion of its own.
- A masked or blended stand-in needs an image with alpha (32 bit TGA, or a DDS with alpha), else it is drawn opaque. An opaque
  stand-in ignores the image's alpha.
- A cubemap's six faces are six textures, so each takes its own loose file by its name (`Package\\Group\\FaceName`). All six must
  use the same format and size. A cubemap is drawn from one mip, so BC6H and BC7 faces still need their mips in the file, but only
  the first mip the detail setting picks is used. A skybox made of ordinary textures on a sky mesh needs nothing special.
- The graphics card gets BC6H as half floats, but the engine's own drawing writes 8 bit colour, so values above 1.0 in an HDR
  texture are cut off unless the renderer's lighting does its own tone mapping.
- Only plain textures take a loose file, not generated, scripted or render-target ones.
- Who wins: the first mod in `-MODS=` that has a file for the texture, but only if it is at or above the mod whose package the
  texture came from. A file in a lower mod than the package's is ignored, so a mod's own package is never overridden by a
  mod it has priority over. A texture from the game's own packages can be replaced by any mod.
- The log (`TexMod:` lines) says how many loose textures each mod has, each one used, and each one left out and why.
- Memory: a 4096x4096 texture takes about 85 MB with its mips as TGA or plain DDS, and about 21 MB as BC7 (11 MB as BC1). Every replaced texture of a map is read when the map loads, so a map with many of them loads
  slower; compressed DDS files load fastest.

## HD fonts

A font is a list of page textures plus one rectangle per character, and that rectangle is both where the character is on the
page and how big it is on screen. So a font mod does not replace the font package: it supplies bigger pages, and the engine
draws from them at the same on-screen size.

```
MyFontMod\
    mod.ini
    Fonts\OrbitBold8.tga        (or .dds; page 0 of the font OrbitBold8; OrbitBold8_0.tga is the same)
    Fonts\OrbitBold15.tga
    Fonts\SomeFont_1.tga        (page 1 of a font that has more than one page)
```

- The name is the font object's name; the number after the underscore is its page (0 first).
- A page is a `.tga` (24 or 32 bit truecolor, plain or run length coded) or a `.dds` with the same layout as the game's own page,
  a whole number times bigger in both directions and a power of two (for example 4096x512 for a 1024x128 page). Alpha is kept.
- A `.dds` can be DXT1/BC1, DXT3/BC2, DXT5/BC3, BC7, or plain 8 bit channels. Block compressed pages (BC1 to BC3 and BC7) go to the
  graphics card as they are, so they need their own mips: export with "generate mipmaps". A BC7 page without all its mips is left
  out; a BC1 to BC3 page without them is decoded and its mips are made. BC6H is not useful for fonts and signed BC6H, BC4 and BC5 are not read.
- If a page has both a `.tga` and a `.dds`, the `.tga` is used. A page that does not fit is left out and the reason is written to
  the log (`FontMod:`).
- The engine builds the smaller mip levels itself and blends the text by alpha, so the edges are soft.
- The first mod in the list that has a page for a font wins. Fonts no mod supplies draw exactly as before.

## Limits

- Replacing a package works when the new one keeps the names and classes other packages import from it.
- Scripts (`.u`): functions, states, default properties and script-only classes can change, and new subclasses can be added.
  Variables cannot be added to a native class (`Actor`, `Pawn` ...) and new native functions need C++, because the port's native
  class layouts are generated from the game's own scripts (`docs/findings.md`).
