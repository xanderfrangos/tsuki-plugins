From [moonlight-qt-cui](https://github.com/xanderfrangos/moonlight-qt-cui) at `3d9f1f65`, `app/shaders`, unchanged.

- `*.fxc` are the compiled shaders that go into the plugin.
- `*.hlsl` and `*.hlsli` are their sources. `build_hlsl.bat` shows how each one was compiled.
- FSR1 is AMD's, under the MIT licence in its files. MAKO Scaler is from [MAKO](https://github.com/eugeniosegala/MAKO), GPLv3. Debanding is from libplacebo, LGPL 2.1 or later.
- The blue noise in `../blue_noise.h` was made with libplacebo's `pl_generate_blue_noise`.
