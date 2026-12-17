# Curved top surfaces (ZEBU)

Gently sloped top surfaces are printed as a few layers that follow the surface instead of planar stair steps. The
option is off by default (`zebu_curved_tops`, Quality tab) and needs a toolhead model on the printer
(`zebu_head_model`).

## Toolhead model

`resources/zebu/heads/<id>.json` is a height map of the toolhead's underside around the nozzle tip (0.2 mm cells,
each the lowest point of the CAD in it, rounded down), made from the toolhead's CAD by
`scripts/zebu/heads/stl_to_head.py`. Every check below compares the print with it.

## Analysis (`Zebu/CurvedTops.cpp`)

- **Patches**: faces facing up, on top of the mesh and no steeper than the slope limit, connected by a shared vertex.
  Patches flatter than 0.5° or smaller than 1 mm² stay planar.
- **Steps**: only the top curved layer reaches a patch's outline. The curved layer `d` layers below the surface covers
  the patch shrunk by `d × step_width`. Under a point covered by `n` curved layers the planar layers stop at the lowest
  of them: at most half a layer above its bottom where all of them cover the point (that layer fills the stair steps),
  not above its bottom elsewhere (`planar_layer_kept()`). So beside a curved layer the planar layers are never higher
  than it, and one layer higher only a step away. `step_width` is where the nozzle's cone is 1.5 layers high.
- **Groups**: patches closer than 4 mm to each other (a top cut by engravings) are printed together: the deepest curved
  layer of all of them, then the next one. They are checked together, against what is printed at each depth: their own
  curved layer, the steps, the object's planar layers up to the layer the curved layers are printed with, and the
  other objects. While a group fails, its worst patch is taken out and checked alone, with the others complete around
  it, which is how it is printed if it passes: whatever is printed later is lower than complete.
- **Near the nozzle** (4 mm) nothing may be above the head, within half a layer (the planar layers next to a curved
  surface are steps of that size anyway, and each cell of the 0.5 mm grid keeps its highest point). The patch's own
  surface, and the object's surface that rises no faster than the slope limit, are covered by the nozzle's cone.
  Farther, everything stays `zebu_curved_top_margin` below the head.

## Slicing and G-code (`Zebu/CurvedTopsSlicing.cpp`, `GCode.cpp`)

- `zebu_plan_curved_tops()` (slicing step) builds one `CurvedTopPlan` per printable patch, with its footprint per depth
  (polygon offsets), and cuts the curved layers' room out of the planar layers. If a patch of a group cannot be printed
  curved (too close to the bed, too thin under it), its whole group stays planar.
- `zebu_make_curved_tops()` makes the curved layers' paths (walls, then solid infill, the top one monotonic) and
  stores them on the layer holding the group's top, group by group and depth by depth. A path is cut where it passes
  from the curved layer below to the planar layers: there `ExtrusionPath::zebu_curved` is `n + 1` and the G-code
  generator sets the flow from the gap down to the planar layers kept under `n` curved layers.
- Between two blocks (one curved layer of one patch) the nozzle lifts over the print; inside a block it moves along
  the surface between paths less than 2 mm apart.
