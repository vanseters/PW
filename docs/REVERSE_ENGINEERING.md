# Reverse-engineering notes

Target: `Pacific Warriors.exe` (PE32, 671,744 bytes, MSVC, Direct3D 5 `IDirect3DDevice2`, DirectSound, MCI CD audio).
Addresses are virtual addresses in that executable (image base 0x400000).

## Disc and installer

* `Pw.cue/Pw.bin`: track 1 MODE2/2352 (CD-ROM XA form 1: 2048 data bytes at offset 24 of each 2352-byte sector),
  tracks 2–8 CD-DA audio.
* `SETUP.EXE` (54 MB): small MSVC stub + overlay at the end of the last PE section. The overlay is a chain of blocks
  `u32 type, u32 size, payload[size]`. Compressed payloads start with `u32 uncompressedSize`.
  * `0x11239` dialog templates, `0x11235` background image, `0x1123e` strings, `0x11241` registry entries,
  * `0x1123a` **file table**, `0x7f7f` **file data area**.
* Compression (stub @0x408c98–0x4094fd) is gzip-style inflate with three changes:
  4-bit block header (bit 3 = final; type 5 = fixed Huffman, 6 = dynamic, 7 = stored), stored blocks have a 16-bit
  length without the one's complement, and the code-length alphabet order is `18,17,16,0,1,…,15`.
* File table entry: `u32 offset, u32 compSize, u32 size, u32 crc, u32 8, u32 1, u32 index, FILETIME×3, char name[]`.
  File data is at `dataArea + offset + 4`.

## Archives

* `Pw.dat`: `u32 count`, then `count × {char name[248]; u32 start; u32 end}`; data follows. 602 textures (PCX),
  472 models (BSP), 34 sounds, 104 speech files.
* `PW.Q` (loader @0x4778a0): `u32 nTex, u32 nTiles`, `nTex × {u32 hash, u32 info}`,
  `nTiles × 66920` bytes = `{i32 quad[85]; char name[16]; float height[129][129]}`, then
  `nTex × {u8 pixels[128*128]; u8 palette[768]}`.
  * `quad[]` holds texture indices for four row-major levels: 1, 2×2, 4×4, 8×8 (leaf = 16×16 cells).
  * Heights: row = z, column = x; world y = −height (y points down). Cell = 64 world units, tile = 8192.
  * Level `tile name x z` places a tile at grid (x, z) ∈ [−6, 6]; empty cells use the weather's sea tile.

## Models (`meshes\*.bsp`, loader @0x458020)

```
u32 nMat;    nMat × 32   { u8 colors[9] (ambient, diffuse, specular RGB); char texture[23] }
u32 nVert;   nVert × 60  { float x, y, z; runtime[12] }
u32 nCorner; nCorner × 16 { i32 vertex; i32 next; float u, v }     polygon corner linked lists
u32 nFace;   nFace × 12  { i32 material; i32 firstCorner; runtime }
u32 nNode;   nNode × 56  { float bbmin[3], bbmax[3], plane[4]; i32 face, front, back, leaf }
u32 nLeaf;   nLeaf × 8   { i32 face; i32 next }
```
Texture names ending in .TGA/.BMP/.GIF/.JPG are loaded as `textures\NAME.PCX` (@0x450740).

## Rendering

* Software transform & lighting; D3D `TLVERTEX` primitives. Projection: 60° horizontal FOV, near 1, far 10000 (@0x43fe3a).
* Render-state presets (@0x45ad90): 0 opaque + fog; 1 ONE/INVSRCCOLOR; 2 ZERO/INVSRCCOLOR; 3 ONE/ONE; 4 SRCALPHA/INVSRCALPHA.
* Terrain renderer works in cell units (camera ×1/64, y negated) with a ROAM-style quadtree (@0x4738a0).

## Simulation

* Main loop (@0x43cf36): 32 ms per tick; entity `think` receives `dt = 1/30` (@0x44266e, constant 0x3d088889).
* Player (`think` @0x41b3d0, vtable @0x48ef98): position +0xd4, Euler angles +0xe0 (pitch, yaw, roll), velocity +0xec,
  axes +0xf8/+0x104/+0x110, energy +0xcc, max energy +0xd0, heading accumulator +0x14c, pitch accumulator +0x148,
  visual roll +0x150, speed +0x16c, dive boost +0x28c, speed limits +0x29c/+0x2a0, steering +0x294/+0x298,
  wing spots +0x2a4 (count +0x2d4), landing state +0x460.
* Input (@0x425920) produces `{float pitch, float roll, u32 buttons}` (bit0 fire, bit1/2 speed, bits4–7 special select,
  bit8/9 cycle weapons) and calls player +0x13c setter (@0x41d360).
* Weapon names → ids (@0x425f90): machinegun 0, laserbullet 1, glowbullet 2, smallcannonbullet 3,
  mediumcannonbullet 4, normalmissile 7, seekingmissile 8.
* Entity classes (parsers @0x4263d0–0x42ada0): player, building, balloon, cannon, car, ship, speedboat, plane, floater,
  lighttower, looker, lamppost, powergenerator, lightglobe, powerup, watervortex.
  `entity NAME CLASS hitpoints score`.
* Script parser @0x432xxx–0x436xxx; zones run concurrently and synchronise through `setflag`/`flagset`.

## Front end and HUD

* Menu tree and help strings @0x49dffc–0x49e2ec; mesh globals filled @0x43ff9a.
  Item i of n: `y = 1.5·i − 3 + adj(n)`, `z = 20 − pop`; selected `pop += 0.8` (≤ 4), others `pop *= 0.8` (@0x46fc6d).
* HUD blit `(tex, x, y, 128, srcX, srcY, w, h)` (@0x456150). Atlases: `if2` panels/labels (language-specific),
  `if6` frames, `if4` digits (glyph table @0x496504), `tgtbox`, `arrow_r` mesh.
  Energy panel @0x430440, score @0x430610, weapons @0x4308b0.

## Audio

* Music (@0x441580): theme N plays CD track N+1 when its first level starts; menu/other states use tracks 3, 6, 7.
* Speech (@0x438d70): `a_pp\<language>\NN_M.wav` loaded per level.
