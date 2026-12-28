# Prism Rack 2

An insert effect plugin for Akai MPC standalone hardware, by Brito Worx.

_Describe what the plugin does here. This file is included in the distributable zip._

## Build

```
python tools/build.py plugins/Prism Rack 2
python tools/package.py plugins/Prism Rack 2
```

## Project layout

- `plugin.json` - manifest (name, manufacturer, uid). The `uid` must match the C++ `uniqueId`.
- `src/PrismRack2.cpp` - the plugin source (parameters and DSP).
- `ui.json` - which parameters appear on the MPC screen, in which order.
- `build/` - build output (the deployable `Brito Worx - VST - Prism Rack 2` folder lives here).
- `dist/` - zips produced by `package.py`.
