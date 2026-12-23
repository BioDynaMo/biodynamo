# BioDynaMo Holiday Tree ("Easter Egg end of the year 2026" pun absolutely intended ^_^ ) Demo

An interactive agent-based simulation where a scattered cloud of progenitor cells dynamically **clusters, repels, proliferates, and self-organizes** into a 6-tier 3D conifer, while red ornament cells migrate outward and space themselves via lateral repulsion, two contrasting helical garlands climb the boughs, and a golden 12-ray star blooms at the apex.

## What Changed vs. v1
- **True morphogenesis & dynamics:** Cells now start loosely scattered and visibly condense into 6 flared pine tiers with staggered radial boughs through short-range homotypic cohesion (`ForEachNeighbor`) balanced against BioDynaMo's built-in mechanical repulsion (`MechanicalForcesOp`) and contact-inhibited proliferation (`AlwaysCopyToNew()`).
- **Self-spacing ornaments:** Red baubles (`color_id_ = 2`) migrate radially onto the outer bough tips and repel nearby baubles, preventing clumping.
- **Clean garlands (no apex hairball):** Uses two opposing garlands with distinct diameters (`2.4` cyan, `3.0` pale gold) and short tapering side twigs (`1.55 -> 1.05`) that stop below the star.
- **Bounded 3D star:** 12 radiating spikes bounded by Euclidean distance from the apex hub (`color_id_ = 3`).
- **ParaView preset (`render_festive.py`):** Replaces default blue background, Cool-to-Warm colors, and yellow neurite beads with a dark scientific canvas, 4-class discrete `Agent Type` palette, and oriented 3D cylinders for `NeuriteElement`.

## Build & Run

If you already have a working BioDynaMo demo folder, you can simply drop `src/festive_simulation.h` and `src/festive_simulation.cc` into it, or build standalone:

```bash
bdm build
bdm run
```

## Visualize in ParaView

1. Launch ParaView (`bdm view` in GitHub Codespaces, or `paraview` locally).
2. Open **Tools → Python Shell → Run Script...** and select `render_festive.py`.
3. Press **Play** to watch the initial cell cloud cluster, repel, sort ornaments, wrap garlands, and bloom the apical star (or stay on the last frame for the final snapshot).
