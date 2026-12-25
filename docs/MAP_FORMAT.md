# How an area is built (from the farm, day 3 of spring)

- An area is one TMD model: header (id, flags, object count), then 28-byte object records
  (vertices, normals, polygons, scale). Behind the records: a clip distance and one centre per object.
- `farm_model` is at 0x80128818 (model pointer, centres pointer).
- Farm: 294 objects, 4,246 polygons, 50 texture page/palette pairs, x -11200..16260, z -12800..8000, y -1800..660
  (y points down). Texture coordinates and vertex colours are in each polygon; the shading is painted in the colours.
- `model_draw_visible` (0x8001C0D4) tests each centre against four view planes and draws the object with
  `model_draw_tmd_object` (0x8001C37C). Every vertex passes through the 3D unit there, so real depth is available.
- View matrix 0x80061E08 (rotation, then translation at +20), four view planes 0x80061EA8, eye 0x80061EC8.
- Characters, stones, weeds and wood are flat sprites placed with a projected point (`gte_project_vertex`).
- Interaction zones: 50 records of 44 bytes at 0x8009F79C (flags, id, ..., min at +14, max at +20).
- The ground's grass can be told from its soil by texture colour at a world position: `mapmodel.py` draws exactly that.
