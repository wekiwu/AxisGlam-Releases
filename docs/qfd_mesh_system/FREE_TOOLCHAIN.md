# Free Toolchain for CFD + QFD + Animation

This QFD pipeline is designed to work with free/open-source tools.

## Recommended tools

- OpenFOAM: GPL (free, copyleft obligations)
- SU2: LGPL (free, reciprocal obligations)
- Gmsh: GPL (free)
- ParaView: BSD-style (free)
- Python 3: PSF license (free)

## Commercial policy mode

- `strict-commercial` mode (default in `run_full_qfd_pipeline.py`) blocks external OpenFOAM/SU2 execution.
- This mode is designed for commercial distribution paths that must avoid copyleft solver obligations.
- `oss-research` mode enables OpenFOAM/SU2 solver execution for internal/open-source workflows.

## Compliance notes

- Keep solver version + license metadata in evidence records.
- Preserve third-party notices when distributing generated tool bundles.
- Do not ingest proprietary meshes/results without explicit rights.
- If using copyleft tools (GPL/LGPL), satisfy all notice/source-linking obligations before distribution.

## Minimum evidence metadata to store per run

- Solver name and version
- Input case identifier
- Date/time and operator
- Output file hashes
- License reference URL
