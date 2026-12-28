# Third-party notices

P2 Unified TCP/IP Stack is Copyright (c) 2026 Terry E. Trapp, KE4PJW, under the MIT License (see `LICENSE`).
It includes work by others, all of it under the MIT License. Their copyright stays with them. Keep these notices, and the
ones inside the files, when you pass the files on.

| File | Work of | Copyright notice | Changes made here |
|---|---|---|---|
| `eth_lan8720.spin2` (receive and transmit method, smart pin set-up) | Nicolas Benezan (ManAtWork): `EthPhy_RMII.spin2`; and Jesse Burt: [lan8720-spin](https://github.com/avsa242/lan8720-spin), through which it came to this project | Nicolas Benezan (ManAtWork); Copyright 2023 Jesse Burt | Rewritten as a driver for this stack |
| `micro_sd_fat32_fs.spin2` | Chris Gadd; Stephen M Moraco, Iron Sheep Productions: [P2-uSD-FAT32-FS](https://github.com/ironsheep/P2-uSD-FAT32-FS) 1.9.1 (pre-release) | Copyright (c) 2023 Chris Gadd; Copyright (c) 2026 Iron Sheep Productions, LLC | Converted for Spin Tools by `tools/convert_sd_driver.pl` |
| `isp_stack_check.spin2` | Stephen M Moraco, from the same release | Copyright (c) 2024 Iron Sheep Productions, LLC | None |
| `jm_strings.spin2` | Jon McPhalen, as shipped with Spin Tools | Copyright (c) 2011-2022 Jon McPhalen | None |
| `jm_nstr.spin2` | Jon McPhalen, as shipped with Spin Tools | Copyright (c) 2020-2023 Jon McPhalen | None |
| `tools/jm_fullduplexserial.spin2` | Jon McPhalen, based on work by Chip Gracey, as shipped with Spin Tools | No copyright line in the file | None |
| `tools/MD5.spin2` | Robert Quattlebaum: "MD5 Hash (Spin)", Parallax Object Exchange 2083 | No copyright line in the file | Converted to Spin2 by Terry E. Trapp, KE4PJW |

## The MIT License, as it applies to each of the above

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
