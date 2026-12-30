# Amber cell

The rotating cartridge on the equipment screen is a new model described by
`reactor.sculta`. Its outline, rims, ribs, and contacts are 15 watertight
components. Sculta is an offline tool and isn't embedded in the game.

To regenerate the checked-in render data, run from the engine directory:

```sh
python3 tools/model.py --sculta /path/to/sculta
```

The generator was tested with the [Sculta 0.5.1 release](https://github.com/wrong-nebula/sculta/releases/tag/v0.5.1).
The Linux amd64 musl archive has SHA-256
`21dab1a66b001a521b266c1b82877d50501f5e684f0ff15185d5ae989104d10d`.

Sculta exports all parts as a strict Z-up OBJ scene. The importer triangulates
convex faces, omits hidden contact caps, shares fixed-point vertices (1/8192
units), computes flat normals, and tags surface bands for shading. The baked
array contains 276 positions and 456 triangles. The C renderer transforms
vertices and normals once per pose, culls backfaces, sorts by mean depth, and
emits flat-lit RDPQ triangles over the attached framebuffer. The illumination
uses a rotating key reflection, an amber edge and a pulsing emissive chamber.
The prop needs no Z buffer. Centroid sorting is intended for this small model,
not general intersecting geometry.
