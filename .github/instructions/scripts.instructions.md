---
applyTo: "scripts/**"
---
Pipeline ordering matters: `scripts/pipeline.sh` holds the steps that make the generated files, in their order. Other scripts call it and run no such step themselves.
An image is built with `scripts/build-board.sh`, which runs the pipeline before the compile.
Never use `esphome run` — use `esphome upload --device=IP` for OTA or `esphome compile` for build-only.
Scripts must work from the repo root directory.