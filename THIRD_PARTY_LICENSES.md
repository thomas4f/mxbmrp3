# Third Party Licenses

This project includes code and assets from the following third-party projects.
Entries marked **development only** are present in the source tree but are not
compiled into, or shipped with, the plugin.

Every entry's **License:** (an SPDX expression) and **Ships in:** lines are what
the release SBOM (`mxbmrp3.cdx.json`, made by `tools/gen_sbom.py`) lists, so a
new entry needs both; the `sbom` test gate fails without them.

The SIL Open Font License 1.1 and the Apache License 2.0 are referenced by several
entries below; both are reproduced in full at the end of this file, as those
licenses require when the covered files are redistributed.

Twitch and YouTube, and their logos, are trademarks of their respective owners.
The plugin shows the official logos unaltered, only to mark which platform a
chat message came from, and is not affiliated with or endorsed by either.

---

## Gamepad Viewer

**License:** MIT
**Ships in:** data pack
**Project:** https://github.com/e7d/gamepad-viewer
**Used for:** Gamepad widget textures (controller button/stick graphics)

```
MIT License

Copyright (c) 2017-2020 Michaël "e7d" Ferrand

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
```

---

## JSON for Modern C++ (nlohmann/json)

**License:** MIT
**Ships in:** plugin
**Project:** https://github.com/nlohmann/json
**Used for:** JSON parsing and serialization

```
MIT License

Copyright (c) 2013-2025 Niels Lohmann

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
```

---

## miniz

**License:** MIT
**Ships in:** plugin
**Project:** https://github.com/richgel999/miniz
**Author:** Rich Geldreich
**Used for:** ZIP file compression/decompression

```
MIT License

Copyright 2013-2014 RAD Game Tools and Valve Software
Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC

All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

---

## cpp-httplib

**License:** MIT
**Ships in:** plugin
**Project:** https://github.com/yhirose/cpp-httplib
**Author:** Yuji Hirose
**Used for:** Embedded HTTP server for web overlay SSE streaming

```
MIT License

Copyright (c) 2017 yhirose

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
```

---

## NSIS (Nullsoft Scriptable Install System)

**License:** Zlib AND CPL-1.0
**Ships in:** development only
**Project:** https://nsis.sourceforge.io
**Author:** NSIS Contributors
**Used for:** The Windows installer up to 1.37.1, since replaced by the MSI;
`packaging/mxbmrp3.nsi` is kept but no longer built. Setup.exe and its
uninstaller contain the NSIS installer stub, the nsDialogs, LangDLL and System
plug-ins, the Modern UI icons and the LZMA decompression module

```
Copyright (C) 1999-2021 Nullsoft and Contributors

This software is provided 'as-is', without any express or implied warranty. In
no event will the authors be held liable for any damages arising from the use
of this software.

Permission is granted to anyone to use this software for any purpose, including
commercial applications, and to alter it and redistribute it freely, subject to
the following restrictions:

  1. The origin of this software must not be misrepresented; you must not claim
     that you wrote the original software. If you use this software in a
     product, an acknowledgment in the product documentation would be
     appreciated but is not required.

  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.

  3. This notice may not be removed or altered from any source distribution.
```

The LZMA compression module for NSIS, by Igor Pavlov and Amir Szekely, is
licensed under the Common Public License version 1.0 and used unmodified, under
the special exception below. It is provided without warranty of any kind,
express or implied, and its contributors exclude all liability for damages, as
set out in that license. Its source code is available from
https://nsis.sourceforge.io.

```
SPECIAL EXCEPTION FOR LZMA COMPRESSION MODULE

Igor Pavlov and Amir Szekely, the authors of the LZMA compression module for
NSIS, expressly permit you to statically or dynamically link your code (or bind
by name) to the files from the LZMA compression module for NSIS without
subjecting your linked code to the terms of the Common Public license version
1.0. Any modifications or additions to files from the LZMA compression module
for NSIS, however, are subject to the terms of the Common Public License version
1.0.
```

---

## WiX Toolset

**License:** MS-RL
**Ships in:** installer (MSI)
**Project:** https://wixtoolset.org
**Author:** .NET Foundation and contributors
**Used for:** The MSI installer (`mxbmrp3-Setup.msi`). It contains the WixUI
dialogs, bitmaps and icons and the WixToolset.Util custom action library
(used to delete a folder tree), from WiX Toolset 5.0.2, used unmodified.
Their source code is available from
https://github.com/wixtoolset/wix/tree/v5.0.2

```
Copyright (c) .NET Foundation and contributors.

Microsoft Reciprocal License (MS-RL)

This license governs use of the accompanying software. If you use the software,
you accept this license. If you do not accept the license, do not use the
software.

1. Definitions
The terms "reproduce," "reproduction," "derivative works," and "distribution"
have the same meaning here as under U.S. copyright law.
A "contribution" is the original software, or any additions or changes to the
software.
A "contributor" is any person that distributes its contribution under this
license.
"Licensed patents" are a contributor's patent claims that read directly on its
contribution.

2. Grant of Rights
(A) Copyright Grant- Subject to the terms of this license, including the license
conditions and limitations in section 3, each contributor grants you a
non-exclusive, worldwide, royalty-free copyright license to reproduce its
contribution, prepare derivative works of its contribution, and distribute its
contribution or any derivative works that you create.
(B) Patent Grant- Subject to the terms of this license, including the license
conditions and limitations in section 3, each contributor grants you a
non-exclusive, worldwide, royalty-free license under its licensed patents to
make, have made, use, sell, offer for sale, import, and/or otherwise dispose of
its contribution in the software or derivative works of the contribution in the
software.

3. Conditions and Limitations
(A) Reciprocal Grants- For any file you distribute that contains code from the
software (in source code or binary format), you must provide recipients the
source code to that file along with a copy of this license, which license will
govern that file. You may license other files that are entirely your own work
and do not contain code from the software under any terms you choose.
(B) No Trademark License- This license does not grant you rights to use any
contributors' name, logo, or trademarks.
(C) If you bring a patent claim against any contributor over patents that you
claim are infringed by the software, your patent license from such contributor
to the software ends automatically.
(D) If you distribute any portion of the software, you must retain all
copyright, patent, trademark, and attribution notices that are present in the
software.
(E) If you distribute any portion of the software in source code form, you may
do so only under this license by including a complete copy of this license with
your distribution. If you distribute any portion of the software in compiled or
object code form, you may only do so under a license that complies with this
license.
(F) The software is licensed "as-is." You bear the risk of using it. The
contributors give no express warranties, guarantees or conditions. You may have
additional consumer rights under your local laws which this license cannot
change. To the extent permitted under your local laws, the contributors exclude
the implied warranties of merchantability, fitness for a particular purpose and
non-infringement.
```

---

## stb_truetype

**License:** MIT OR Unlicense
**Ships in:** development only
**Project:** https://github.com/nothings/stb
**Author:** Sean Barrett
**Used for:** Rasterizing .ttf into the PiBoSo .fnt atlases (tools/fontgen) - **development only**

```
stb_truetype.h - v1.28 - public domain
authored from 2009-2021 by Sean Barrett / RAD Game Tools

Dual-licensed; either of the two below, at your option.

ALTERNATIVE A - MIT License

Copyright (c) 2017 Sean Barrett

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

ALTERNATIVE B - Public Domain (www.unlicense.org)

This is free and unencumbered software released into the public domain.
Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
software, either in source code form or as a compiled binary, for any purpose,
commercial or non-commercial, and by any means.

In jurisdictions that recognize copyright laws, the author or authors of this
software dedicate any and all copyright interest in the software to the public
domain. We make this dedication for the benefit of the public at large and to
the detriment of our heirs and successors. We intend this dedication to be an
overt act of relinquishment in perpetuity of all present and future rights to
this software under copyright law.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

---

## doctest

**License:** MIT
**Ships in:** development only
**Project:** https://github.com/doctest/doctest
**Author:** Viktor Kirilov
**Used for:** Unit and integration test framework - **development only**

```
The MIT License (MIT)

Copyright (c) 2016-2023 Viktor Kirilov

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
```

---

## Font Awesome

**License:** CC-BY-4.0
**Ships in:** data pack
**Project:** https://fontawesome.com
**Author:** Fonticons, Inc.
**Used for:** Icon graphics (in-game rider markers from v4; in-game UI icons and web overlay SVG icons from v7 Free)

```
Icons - CC BY 4.0 License
https://creativecommons.org/licenses/by/4.0/

Fonts - SIL OFL 1.1 License
https://openfontlicense.org

Code - MIT License
https://opensource.org/licenses/MIT

Copyright 2024 Fonticons, Inc.
```

---

## IBM Plex Sans

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/IBM+Plex+Sans
**Designer:** Mike Abbink, Bold Monday
**Used for:** UI font (Carbon themes)

```
SIL Open Font License, Version 1.1

Copyright © 2017 IBM Corp. with Reserved Font Name "Plex"

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: http://scripts.sil.org/OFL
```

---

## IBM Plex Mono

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/IBM+Plex+Mono
**Designer:** Mike Abbink, Bold Monday
**Used for:** UI font (Carbon themes)

```
SIL Open Font License, Version 1.1

Copyright © 2017 IBM Corp. with Reserved Font Name "Plex"

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: http://scripts.sil.org/OFL
```

---

## Roboto Mono

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Roboto+Mono
**Designer:** Christian Robertson
**Used for:** UI font

```
SIL Open Font License, Version 1.1

Copyright 2015 The Roboto Mono Project Authors
(https://github.com/googlefonts/robotomono)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Fuzzy Bubbles

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Fuzzy+Bubbles
**Designer:** Robert Leuschke
**Used for:** UI font

```
SIL Open Font License, Version 1.1

Copyright 2005 The Fuzzy Bubbles Project Authors
(https://github.com/googlefonts/fuzzy-bubbles)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://scripts.sil.org/OFL
```

---

## Tiny5

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Tiny5
**Designer:** Stefan Schmidt
**Used for:** UI font

```
SIL Open Font License, Version 1.1

Copyright 2022-2024 The Tiny5 Project Authors
(https://github.com/Gissio/font_tiny5)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://scripts.sil.org/OFL
```

---

## Theme UI fonts (Geist, Geist Mono, Inter, Manrope, Open Sans, Outfit, Sora, Space Grotesk)

**License:** OFL-1.1
**Ships in:** data pack
**Projects:**
- Geist: https://fonts.google.com/specimen/Geist
- Geist Mono: https://fonts.google.com/specimen/Geist+Mono
- Inter: https://fonts.google.com/specimen/Inter
- Manrope: https://fonts.google.com/specimen/Manrope
- Open Sans: https://fonts.google.com/specimen/Open+Sans
- Outfit: https://fonts.google.com/specimen/Outfit
- Sora: https://fonts.google.com/specimen/Sora
- Space Grotesk: https://fonts.google.com/specimen/Space+Grotesk

**Used for:** UI fonts (static Regular/SemiBold instances of the variable fonts)

All eight are under the one SIL Open Font License below; their copyright
notices:

```
Copyright 2024 The Geist Project Authors (https://github.com/vercel/geist-font.git)
Copyright 2016 The Inter Project Authors (https://github.com/rsms/inter)
Copyright 2019 The Manrope Project Authors (https://github.com/googlefonts/manrope)
Copyright 2020 The Open Sans Project Authors (https://github.com/googlefonts/opensans)
Copyright 2021 The Outfit Project Authors (https://github.com/Outfitio/Outfit-Fonts)
Copyright 2019 The Sora Project Authors (https://github.com/sora-xor/sora-font)
Copyright 2020 The Space Grotesk Project Authors (https://github.com/floriankarsten/space-grotesk)
```

---

## VT323

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/VT323
**Designer:** Peter Hull
**Used for:** UI font

```
SIL Open Font License, Version 1.1

Copyright 2011, The VT323 Project Authors (peter.hull@oikoi.com)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://scripts.sil.org/OFL
```

---

## Press Start 2P

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Press+Start+2P
**Designer:** CodeMan38
**Used for:** UI font (Retro themes)

```
SIL Open Font License, Version 1.1

Copyright 2012 The Press Start 2P Project Authors (cody@zone38.net),
with Reserved Font Name "Press Start 2P".

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://scripts.sil.org/OFL
```

---

## Silkscreen

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Silkscreen
**Designer:** Jason Kottke
**Used for:** UI font

```
SIL Open Font License, Version 1.1

Copyright 2001 The Silkscreen Project Authors
(https://github.com/googlefonts/silkscreen)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://scripts.sil.org/OFL
```

---

## DSEG

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://github.com/keshikan/DSEG
**Designer:** keshikan
**Used for:** UI fonts: LCD14 Regular and Bold, a Modified Version of DSEG14
Classic, and LCD7 Bold Italic, a Modified Version of DSEG7 Classic (wider dot
and space, plus added comma, question mark, plus and slash in LCD7; renamed as
the Reserved Font Name requires; `tools/fontgen/derive_lcd14.py`,
`tools/fontgen/derive_lcd7.py`)

```
SIL Open Font License, Version 1.1

Copyright (c) 2018, keshikan (http://www.keshikan.net),
with Reserved Font Name "DSEG".

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Doto

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Doto
**Designer:** Oliver Lalan
**Used for:** UI font (dot-matrix LCD; Regular and Bold cut from the variable
font at square dots)

```
SIL Open Font License, Version 1.1

Copyright 2024 The Doto Project Authors (https://github.com/oliverlalan/Doto)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Chakra Petch

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Chakra+Petch
**Designer:** Cadson Demak
**Used for:** UI font (SemiBold Italic and Bold Italic)

```
SIL Open Font License, Version 1.1

Copyright 2018 The Chakra Petch Project Authors (https://github.com/m4rc1e/Chakra-Petch.git)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Quantico

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Quantico
**Designer:** MADType
**Used for:** UI font (Bold Italic)

```
SIL Open Font License, Version 1.1

Copyright (c) 2011 Matthew Desmond (http://www.madtype.com | mattdesmond@gmail.com),
with Reserved Font Name "Quantico"

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Tomorrow

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Tomorrow
**Designer:** Tony de Marco, Monica Rizzolli
**Used for:** UI font (SemiBold Italic and Bold Italic; Cabinet themes)

```
SIL Open Font License, Version 1.1

Copyright 2019 The Tomorrow Project Authors (https://github.com/MonicaRizzolli/Tomorrow)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Enter Sansman

**License:** LicenseRef-Enter-Sansman-Freeware
**Ships in:** data pack
**Project:** https://web.archive.org/web/20110518042909fw_/http://digitalgraphiclabs.com/fonts.html
**Designer:** Digital Graphics Labs
**Used for:** UI font

```
THIS SOFTWARE IS BEING DISTRIBUTED AS FREEWARE. IT MAY BE
FREELY USED, COPIED AND DISTRIBUTED, AS LONG AS IT IS NOT SOLD,
AND ALL ORIGINAL FILES ARE INCLUDED, INCLUDING THIS LICENSE.
THE USER IS NOT PERMITTED TO CHARGE FOR DISTRIBUTING THIS SOFTWARE
(EITHER FOR PROFIT OR MERELY TO RECOVER MEDIA AND DISTRIBUTION
COSTS) WHETHER AS A STAND-ALONE PRODUCT, OR AS PART OF A
COMPILATION OR ANTHOLOGY, WITHOUT EXPLICIT PRIOR WRITTEN PERMISSION
OF THE CREATOR.  BY USING THIS SOFTWARE, THE USER AGREES TO
THESE TERMS AND THE TERMS OF THE DISCLAIMER BELOW:

DISCLAIMER:
BECAUSE THIS SOFTWARE IS LICENSED FREE OF CHARGE, THERE IS NO
WARRANTY FOR THE SOFTWARE, TO THE EXTENT PERMITTED BY
APPLICABLE LAW. EXCEPT WHEN OTHERWISE STATED IN WRITING, THE
COPYRIGHT HOLDERS AND/OR OTHER PARTIES PROVIDE THE SOFTWARE "AS
IS," WITHOUT WARRANTY OF ANY KIND, EITHER EXPRESSED OR IMPLIED,
INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE. THE
ENTIRE RISK AS TO THE QUALITY AND PERFORMANCE OF THE SOFTWARE
RESTS WITH THE USER. SHOULD THE SOFTWARE PROVE DEFECTIVE, THE USER
ASSUMES THE COST OF ALL NECESSARY SERVICING, REPAIR OR CORRECTION.

IN NO EVENT, UNLESS REQUIRED BY APPLICABLE LAW OR AGREED TO IN
WRITING, WILL ANY COPYRIGHT HOLDER, OR ANY OTHER PARTY WHO MAY
MODIFY AND/OR REDISTRIBUTE THE SOFTWARE AS PERMITTED ABOVE, BE
LIABLE TO THE USER FOR DAMAGES, INCLUDING ANY GENERAL, SPECIAL,
PUNITIVE, INCIDENTAL OR CONSEQUENTIAL DAMAGES ARISING OUT OF THE
USE OR INABILITY TO USE THE PROGRAM (INCLUDING BUT NOT LIMITED
TO LOSS OF DATA OR DATA BEING RENDERED INACCURATE OR LOSSES
SUSTAINED BY THE USER OR THIRD PARTIES OR A FAILURE OF THE
SOFTWARE TO OPERATE WITH ANY OTHER PROGRAMS), EVEN IF SUCH HOLDER
OR OTHER PARTY HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGES.
```

---

## Audiowide

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Audiowide
**Designer:** Astigmatic
**Used for:** UI font (Cabinet themes)

```
SIL Open Font License, Version 1.1

Copyright (c) 2012, Brian J. Bonislawsky DBA Astigmatic (AOETI)
(astigma@astigmatic.com), with Reserved Font Names "Audiowide".

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Permanent Marker

**License:** Apache-2.0
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Permanent+Marker
**Designer:** Font Diner
**Used for:** UI font (Marker category)

```
Apache License, Version 2.0

Copyright (c) 2010 by Font Diner, Inc. All rights reserved.

Licensed under the Apache License, Version 2.0 (the "License"); you may not use
this file except in compliance with the License. You may obtain a copy of the
License at http://www.apache.org/licenses/LICENSE-2.0 - it is also reproduced
in full at the end of this file.
```

---

## Rock Salt

**License:** Apache-2.0
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Rock+Salt
**Designer:** Sideshow
**Used for:** UI font (Marker category)

```
Apache License, Version 2.0

Copyright (c) 2010 by Font Diner, Inc DBA Sideshow. All rights reserved.

Licensed under the Apache License, Version 2.0 (the "License"); you may not use
this file except in compliance with the License. You may obtain a copy of the
License at http://www.apache.org/licenses/LICENSE-2.0 - it is also reproduced
in full at the end of this file.
```

---

## Caveat Brush

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Caveat+Brush
**Designer:** Impallari Type
**Used for:** UI font (Marker category)

```
SIL Open Font License, Version 1.1

Copyright 2015 Google Inc. All Rights Reserved.

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Reenie Beanie

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Reenie+Beanie
**Designer:** James Grieshaber
**Used for:** UI font (Marker category)

```
SIL Open Font License, Version 1.1

Copyright (c) 2010, James Grieshaber (james@typeco.com)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

## Gloria Hallelujah

**License:** OFL-1.1
**Ships in:** data pack
**Project:** https://fonts.google.com/specimen/Gloria+Hallelujah
**Designer:** Kimberly Geswein
**Used for:** UI font (Marker category)

```
SIL Open Font License, Version 1.1

Copyright (c) 2010, Kimberly Geswein (kimberlygeswein.com)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is available with a FAQ at: https://openfontlicense.org
```

---

# Full license texts

The two licenses below are referenced by the font and icon entries above. They
are reproduced here in full because both make doing so a condition of
redistributing the covered files (OFL 1.1 section 2; Apache 2.0 section 4a),
and this file is what ships with the plugin - in the release zip and, on every
install route, inside `mxbmrp3_data.pkz`.

## Microsoft C/C++ runtime

**License:** LicenseRef-Microsoft-Visual-Cpp-Runtime
**Ships in:** plugin
**Project:** https://learn.microsoft.com/cpp/c-runtime-library/
**Author:** Microsoft Corporation
**Used for:** The C runtime and C++ standard library, linked statically into
the plugin (`/MT`), so no Visual C++ Redistributable is needed. Redistributed
under the Microsoft Visual Studio license terms, which need no notice here.

---

## SIL Open Font License, Version 1.1

Applies to: Font Awesome (font builds), IBM Plex Sans, IBM Plex Mono, Roboto
Mono, Fuzzy Bubbles, Tiny5, DSEG, Doto, Chakra Petch, Quantico, Tomorrow,
Audiowide, Caveat Brush, Reenie Beanie, Gloria Hallelujah, Geist, Geist Mono,
Inter, Manrope, Open Sans, Outfit, Sora, Space Grotesk, VT323, Press Start 2P,
Silkscreen. Each font's own copyright notice is in its entry above.

```
-----------------------------------------------------------
SIL OPEN FONT LICENSE Version 1.1 - 26 February 2007
-----------------------------------------------------------

PREAMBLE
The goals of the Open Font License (OFL) are to stimulate worldwide
development of collaborative font projects, to support the font creation
efforts of academic and linguistic communities, and to provide a free and
open framework in which fonts may be shared and improved in partnership
with others.

The OFL allows the licensed fonts to be used, studied, modified and
redistributed freely as long as they are not sold by themselves. The
fonts, including any derivative works, can be bundled, embedded, 
redistributed and/or sold with any software provided that any reserved
names are not used by derivative works. The fonts and derivatives,
however, cannot be released under any other type of license. The
requirement for fonts to remain under this license does not apply
to any document created using the fonts or their derivatives.

DEFINITIONS
"Font Software" refers to the set of files released by the Copyright
Holder(s) under this license and clearly marked as such. This may
include source files, build scripts and documentation.

"Reserved Font Name" refers to any names specified as such after the
copyright statement(s).

"Original Version" refers to the collection of Font Software components as
distributed by the Copyright Holder(s).

"Modified Version" refers to any derivative made by adding to, deleting,
or substituting -- in part or in whole -- any of the components of the
Original Version, by changing formats or by porting the Font Software to a
new environment.

"Author" refers to any designer, engineer, programmer, technical
writer or other person who contributed to the Font Software.

PERMISSION & CONDITIONS
Permission is hereby granted, free of charge, to any person obtaining
a copy of the Font Software, to use, study, copy, merge, embed, modify,
redistribute, and sell modified and unmodified copies of the Font
Software, subject to the following conditions:

1) Neither the Font Software nor any of its individual components,
in Original or Modified Versions, may be sold by itself.

2) Original or Modified Versions of the Font Software may be bundled,
redistributed and/or sold with any software, provided that each copy
contains the above copyright notice and this license. These can be
included either as stand-alone text files, human-readable headers or
in the appropriate machine-readable metadata fields within text or
binary files as long as those fields can be easily viewed by the user.

3) No Modified Version of the Font Software may use the Reserved Font
Name(s) unless explicit written permission is granted by the corresponding
Copyright Holder. This restriction only applies to the primary font name as
presented to the users.

4) The name(s) of the Copyright Holder(s) or the Author(s) of the Font
Software shall not be used to promote, endorse or advertise any
Modified Version, except to acknowledge the contribution(s) of the
Copyright Holder(s) and the Author(s) or with their explicit written
permission.

5) The Font Software, modified or unmodified, in part or in whole,
must be distributed entirely under this license, and must not be
distributed under any other license. The requirement for fonts to
remain under this license does not apply to any document created
using the Font Software.

TERMINATION
This license becomes null and void if any of the above conditions are
not met.

DISCLAIMER
THE FONT SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO ANY WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT
OF COPYRIGHT, PATENT, TRADEMARK, OR OTHER RIGHT. IN NO EVENT SHALL THE
COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
INCLUDING ANY GENERAL, SPECIAL, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL
DAMAGES, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF THE USE OR INABILITY TO USE THE FONT SOFTWARE OR FROM
OTHER DEALINGS IN THE FONT SOFTWARE.
```

---

## Apache License, Version 2.0

Applies to: Permanent Marker, Rock Salt. Each font's own copyright notice is in
its entry above.

```
                                 Apache License
                           Version 2.0, January 2004
                        http://www.apache.org/licenses/

   TERMS AND CONDITIONS FOR USE, REPRODUCTION, AND DISTRIBUTION

   1. Definitions.

      "License" shall mean the terms and conditions for use, reproduction,
      and distribution as defined by Sections 1 through 9 of this document.

      "Licensor" shall mean the copyright owner or entity authorized by
      the copyright owner that is granting the License.

      "Legal Entity" shall mean the union of the acting entity and all
      other entities that control, are controlled by, or are under common
      control with that entity. For the purposes of this definition,
      "control" means (i) the power, direct or indirect, to cause the
      direction or management of such entity, whether by contract or
      otherwise, or (ii) ownership of fifty percent (50%) or more of the
      outstanding shares, or (iii) beneficial ownership of such entity.

      "You" (or "Your") shall mean an individual or Legal Entity
      exercising permissions granted by this License.

      "Source" form shall mean the preferred form for making modifications,
      including but not limited to software source code, documentation
      source, and configuration files.

      "Object" form shall mean any form resulting from mechanical
      transformation or translation of a Source form, including but
      not limited to compiled object code, generated documentation,
      and conversions to other media types.

      "Work" shall mean the work of authorship, whether in Source or
      Object form, made available under the License, as indicated by a
      copyright notice that is included in or attached to the work
      (an example is provided in the Appendix below).

      "Derivative Works" shall mean any work, whether in Source or Object
      form, that is based on (or derived from) the Work and for which the
      editorial revisions, annotations, elaborations, or other modifications
      represent, as a whole, an original work of authorship. For the purposes
      of this License, Derivative Works shall not include works that remain
      separable from, or merely link (or bind by name) to the interfaces of,
      the Work and Derivative Works thereof.

      "Contribution" shall mean any work of authorship, including
      the original version of the Work and any modifications or additions
      to that Work or Derivative Works thereof, that is intentionally
      submitted to Licensor for inclusion in the Work by the copyright owner
      or by an individual or Legal Entity authorized to submit on behalf of
      the copyright owner. For the purposes of this definition, "submitted"
      means any form of electronic, verbal, or written communication sent
      to the Licensor or its representatives, including but not limited to
      communication on electronic mailing lists, source code control systems,
      and issue tracking systems that are managed by, or on behalf of, the
      Licensor for the purpose of discussing and improving the Work, but
      excluding communication that is conspicuously marked or otherwise
      designated in writing by the copyright owner as "Not a Contribution."

      "Contributor" shall mean Licensor and any individual or Legal Entity
      on behalf of whom a Contribution has been received by Licensor and
      subsequently incorporated within the Work.

   2. Grant of Copyright License. Subject to the terms and conditions of
      this License, each Contributor hereby grants to You a perpetual,
      worldwide, non-exclusive, no-charge, royalty-free, irrevocable
      copyright license to reproduce, prepare Derivative Works of,
      publicly display, publicly perform, sublicense, and distribute the
      Work and such Derivative Works in Source or Object form.

   3. Grant of Patent License. Subject to the terms and conditions of
      this License, each Contributor hereby grants to You a perpetual,
      worldwide, non-exclusive, no-charge, royalty-free, irrevocable
      (except as stated in this section) patent license to make, have made,
      use, offer to sell, sell, import, and otherwise transfer the Work,
      where such license applies only to those patent claims licensable
      by such Contributor that are necessarily infringed by their
      Contribution(s) alone or by combination of their Contribution(s)
      with the Work to which such Contribution(s) was submitted. If You
      institute patent litigation against any entity (including a
      cross-claim or counterclaim in a lawsuit) alleging that the Work
      or a Contribution incorporated within the Work constitutes direct
      or contributory patent infringement, then any patent licenses
      granted to You under this License for that Work shall terminate
      as of the date such litigation is filed.

   4. Redistribution. You may reproduce and distribute copies of the
      Work or Derivative Works thereof in any medium, with or without
      modifications, and in Source or Object form, provided that You
      meet the following conditions:

      (a) You must give any other recipients of the Work or
          Derivative Works a copy of this License; and

      (b) You must cause any modified files to carry prominent notices
          stating that You changed the files; and

      (c) You must retain, in the Source form of any Derivative Works
          that You distribute, all copyright, patent, trademark, and
          attribution notices from the Source form of the Work,
          excluding those notices that do not pertain to any part of
          the Derivative Works; and

      (d) If the Work includes a "NOTICE" text file as part of its
          distribution, then any Derivative Works that You distribute must
          include a readable copy of the attribution notices contained
          within such NOTICE file, excluding those notices that do not
          pertain to any part of the Derivative Works, in at least one
          of the following places: within a NOTICE text file distributed
          as part of the Derivative Works; within the Source form or
          documentation, if provided along with the Derivative Works; or,
          within a display generated by the Derivative Works, if and
          wherever such third-party notices normally appear. The contents
          of the NOTICE file are for informational purposes only and
          do not modify the License. You may add Your own attribution
          notices within Derivative Works that You distribute, alongside
          or as an addendum to the NOTICE text from the Work, provided
          that such additional attribution notices cannot be construed
          as modifying the License.

      You may add Your own copyright statement to Your modifications and
      may provide additional or different license terms and conditions
      for use, reproduction, or distribution of Your modifications, or
      for any such Derivative Works as a whole, provided Your use,
      reproduction, and distribution of the Work otherwise complies with
      the conditions stated in this License.

   5. Submission of Contributions. Unless You explicitly state otherwise,
      any Contribution intentionally submitted for inclusion in the Work
      by You to the Licensor shall be under the terms and conditions of
      this License, without any additional terms or conditions.
      Notwithstanding the above, nothing herein shall supersede or modify
      the terms of any separate license agreement you may have executed
      with Licensor regarding such Contributions.

   6. Trademarks. This License does not grant permission to use the trade
      names, trademarks, service marks, or product names of the Licensor,
      except as required for reasonable and customary use in describing the
      origin of the Work and reproducing the content of the NOTICE file.

   7. Disclaimer of Warranty. Unless required by applicable law or
      agreed to in writing, Licensor provides the Work (and each
      Contributor provides its Contributions) on an "AS IS" BASIS,
      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
      implied, including, without limitation, any warranties or conditions
      of TITLE, NON-INFRINGEMENT, MERCHANTABILITY, or FITNESS FOR A
      PARTICULAR PURPOSE. You are solely responsible for determining the
      appropriateness of using or redistributing the Work and assume any
      risks associated with Your exercise of permissions under this License.

   8. Limitation of Liability. In no event and under no legal theory,
      whether in tort (including negligence), contract, or otherwise,
      unless required by applicable law (such as deliberate and grossly
      negligent acts) or agreed to in writing, shall any Contributor be
      liable to You for damages, including any direct, indirect, special,
      incidental, or consequential damages of any character arising as a
      result of this License or out of the use or inability to use the
      Work (including but not limited to damages for loss of goodwill,
      work stoppage, computer failure or malfunction, or any and all
      other commercial damages or losses), even if such Contributor
      has been advised of the possibility of such damages.

   9. Accepting Warranty or Additional Liability. While redistributing
      the Work or Derivative Works thereof, You may choose to offer,
      and charge a fee for, acceptance of support, warranty, indemnity,
      or other liability obligations and/or rights consistent with this
      License. However, in accepting such obligations, You may act only
      on Your own behalf and on Your sole responsibility, not on behalf
      of any other Contributor, and only if You agree to indemnify,
      defend, and hold each Contributor harmless for any liability
      incurred by, or claims asserted against, such Contributor by reason
      of your accepting any such warranty or additional liability.

   END OF TERMS AND CONDITIONS

   APPENDIX: How to apply the Apache License to your work.

      To apply the Apache License to your work, attach the following
      boilerplate notice, with the fields enclosed by brackets "[]"
      replaced with your own identifying information. (Don't include
      the brackets!)  The text should be enclosed in the appropriate
      comment syntax for the file format. We also recommend that a
      file or class name and description of purpose be included on the
      same "printed page" as the copyright notice for easier
      identification within third-party archives.

   Copyright [yyyy] [name of copyright owner]

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
```
