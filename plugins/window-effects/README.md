# Window Effects

Apply window blur, accent tint and glass frame extension to Discord.

- **Accent effect:** choose Gradient, Transparent gradient, Blur or Acrylic, with a tint color and opacity.
- **DWM blur behind:** call `DwmEnableBlurBehindWindow`. This has no blur effect on standard Windows 10/11. It requires a desktop modification such as [DWMBlurGlass](https://github.com/maplespe/DWMBlurGlass) or [OpenGlass](https://github.com/ALTaleX531/OpenGlass).
- **Extend frame into client area:** use the application's margins, remove the extension, extend across the entire window, or specify four margins in physical pixels.

Enable Window transparency in Window Customization and use transparent CSS to see effects behind Discord's content. The effects can be changed while Discord is running.

## Frame extension

Electron also changes frame margins when showing or maximizing a window. Explicit overrides are reapplied after window changes. Application default leaves subsequent margin updates to Electron.

When an override is removed, the plugin clears its margins and asks Windows to refresh the frame. It does not remember margins previously requested by Electron or another modification, so those may only return when that code applies them again.
