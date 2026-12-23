# The libraries inside this firmware, and their licences

Discreet's own code is under the [PolyForm Noncommercial licence](LICENSE). The firmware files (`.bin`) also contain these
libraries, which are other people's work and keep their own licences. Thank you to everyone who wrote them.

| Library | Version | Licence | Copyright |
| --- | --- | --- | --- |
| [ArduinoJson](https://arduinojson.org) | 7.4.3 | MIT | Copyright (c) 2014-2026, Benoit Blanchon |
| [Dimmable Light for Arduino](https://github.com/fabianoriccardi/dimmable-light) | 1.6.0 | LGPL 2.1 | Fabiano Riccardi |
| [HX711 Arduino Library](https://github.com/bogde/HX711) | 0.7.5 | MIT | Copyright (c) 2018 Bogdan Necula |
| [MAX6675 library](https://github.com/adafruit/MAX6675-library) | 1.1.2 | BSD, 3 clauses | Copyright (c) 2019, Limor Fried for Adafruit Industries |
| [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) | 2.6.0 | Apache 2.0 | Ryan Powell and contributors; Apache Mynewt NimBLE |
| [PID](https://github.com/br3ttb/Arduino-PID-Library) | 1.2.1 | MIT | Brett Beauregard |
| [ESP32 Arduino core](https://github.com/espressif/arduino-esp32) | 2.0.17 | LGPL 2.1, with ESP-IDF (Apache 2.0) | Espressif Systems and contributors |

**LGPL 2.1 parts.** You may change those libraries and build the firmware again: the source is in this repository and the steps
are in `BUILDING.md`. You may also reverse engineer the firmware to find faults in such changes. The full text is in
[`licenses/LGPL-2.1.txt`](licenses/LGPL-2.1.txt).

**Apache 2.0 parts.** The full text is in [`licenses/Apache-2.0.txt`](licenses/Apache-2.0.txt).

## The MIT licence

It applies to the libraries marked MIT above, with the copyright line of each.

```
Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## The BSD licence of the MAX6675 library

```
Software License Agreement (BSD License)

Copyright (c) 2019, Limor Fried for Adafruit Industries
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
1. Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holders nor the
names of its contributors may be used to endorse or promote products
derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ''AS IS'' AND ANY
EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
