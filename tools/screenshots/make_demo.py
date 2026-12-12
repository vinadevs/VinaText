"""make_demo.py: the demo folder used for the website and README screenshots (generated content only).

usage: python tools/screenshots/make_demo.py <folder>
"""
import os, sys, math, random, zlib

FILES = {}

FILES['src/main.cpp'] = r'''// Weather station: reads the sensors every minute and keeps a day of readings.
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>
#include "sensor.h"

namespace station
{
    struct Reading
    {
        double temperature = 0.0;   // degrees Celsius
        double humidity = 0.0;      // percent
        double pressure = 0.0;      // hPa
    };

    class Logger
    {
    public:
        explicit Logger(std::size_t capacity) : m_capacity(capacity) {}

        void Add(const Reading& reading)
        {
            if (m_readings.size() == m_capacity) m_readings.erase(m_readings.begin());
            m_readings.push_back(reading);
        }

        double AverageTemperature() const
        {
            if (m_readings.empty()) return 0.0;
            double sum = 0.0;
            for (const auto& r : m_readings) sum += r.temperature;
            return sum / static_cast<double>(m_readings.size());
        }

    private:
        std::size_t m_capacity;
        std::vector<Reading> m_readings;
    };
}

int main()
{
    using namespace std::chrono_literals;
    station::Logger logger(24 * 60);
    Sensor thermometer(SensorKind::Temperature);
    Sensor hygrometer(SensorKind::Humidity);
    Sensor barometer(SensorKind::Pressure);

    for (int minute = 0; minute < 10; ++minute)
    {
        station::Reading reading;
        reading.temperature = thermometer.Read();
        reading.humidity = hygrometer.Read();
        reading.pressure = barometer.Read();
        logger.Add(reading);

        std::cout << "temperature " << reading.temperature << " C, "
                  << "humidity " << reading.humidity << " %, "
                  << "pressure " << reading.pressure << " hPa\n";
        std::this_thread::sleep_for(1s);
    }

    std::cout << "average temperature: " << logger.AverageTemperature() << " C\n";
    return 0;
}
'''

FILES['src/sensor.h'] = r'''#pragma once

enum class SensorKind { Temperature, Humidity, Pressure };

// A simulated sensor: values drift slowly around a typical level.
class Sensor
{
public:
    explicit Sensor(SensorKind kind) : m_kind(kind) {}

    double Read()
    {
        m_step += 0.1;
        switch (m_kind)
        {
        case SensorKind::Temperature: return 21.5 + 2.0 * Wave();
        case SensorKind::Humidity:    return 48.0 + 6.0 * Wave();
        case SensorKind::Pressure:    return 1013.0 + 4.0 * Wave();
        }
        return 0.0;
    }

private:
    double Wave() const { return (m_step - static_cast<int>(m_step)) * 2.0 - 1.0; }

    SensorKind m_kind;
    double m_step = 0.0;
};
'''

FILES['src/main_v1.cpp'] = FILES['src/main.cpp'].replace(
    '    station::Logger logger(24 * 60);\n', '    station::Logger logger(60);\n').replace(
    '    Sensor barometer(SensorKind::Pressure);\n', '').replace(
    '        reading.pressure = barometer.Read();\n', '').replace(
    '''        std::cout << "temperature " << reading.temperature << " C, "
                  << "humidity " << reading.humidity << " %, "
                  << "pressure " << reading.pressure << " hPa\\n";''',
    '''        std::cout << "temperature " << reading.temperature << " C, "
                  << "humidity " << reading.humidity << " %\\n";''').replace(
    '    for (int minute = 0; minute < 10; ++minute)', '    for (int minute = 0; minute < 5; ++minute)')

FILES['README.md'] = '''# Weather Station

A small weather station that reads **temperature**, **humidity** and **pressure** every minute
and keeps the readings of the last day.

## Features

- Three simulated sensors with realistic drift
- A rolling log of 1,440 readings (one day)
- Average temperature of the day
- Plain C++17, no dependencies

## Readings

| Sensor      | Unit | Typical value |
|-------------|------|---------------|
| Temperature | °C   | 21.5          |
| Humidity    | %    | 48            |
| Pressure    | hPa  | 1013          |

## Build

```
cl /std:c++17 /EHsc src\\main.cpp
main.exe
```

> Tip: open `docs/manual.pdf` for the wiring diagram and calibration steps.

See the [changelog](CHANGELOG.md) for what changed in each version.
'''

FILES['CHANGELOG.md'] = '''# Changelog

## 1.1
- Added the barometer (pressure in hPa)
- The log keeps a whole day of readings

## 1.0
- Temperature and humidity sensors
'''

FILES['config.json'] = '''{
  "station": "Garden",
  "interval_seconds": 60,
  "sensors": ["temperature", "humidity", "pressure"],
  "units": { "temperature": "C", "pressure": "hPa" },
  "upload": false
}
'''

def readings():
    lines = ['time,temperature,humidity,pressure']
    for i in range(96):
        h, m = divmod(i * 15, 60)
        t = 18 + 6 * math.sin((i - 30) / 96 * 2 * math.pi)
        lines.append('%02d:%02d,%.1f,%.0f,%.1f' % (h, m, t, 55 - (t - 18) * 2, 1012 + math.cos(i / 15)))
    return '\n'.join(lines) + '\n'
FILES['data/readings.csv'] = readings()

FILES['notes.txt'] = '''To do
- Calibrate the hygrometer against a reference
- Add a rain gauge
- Show the daily chart on the display
'''


def make_png(path, w=1280, h=800):
    """a generated sunset landscape"""
    from PIL import Image, ImageDraw, ImageFilter
    img = Image.new('RGB', (w, h))
    px = img.load()
    for y in range(h):
        t = y / h
        r = int(40 + 215 * min(1, t * 1.6)); g = int(30 + 120 * t ** 1.4); b = int(90 + 60 * (1 - t))
        for x in range(w): px[x, y] = (min(r, 255), min(g, 255), b)
    d = ImageDraw.Draw(img)
    d.ellipse((w * 0.58, h * 0.42, w * 0.58 + 180, h * 0.42 + 180), fill=(255, 214, 120))
    img = img.filter(ImageFilter.GaussianBlur(1))
    d = ImageDraw.Draw(img)
    random.seed(7)
    for layer, (color, base, amp) in enumerate([((92, 52, 88), .62, 90), ((58, 34, 66), .72, 70), ((30, 20, 42), .84, 50)]):
        pts = [(0, h)]
        for x in range(0, w + 40, 40):
            pts.append((x, h * base - amp * (0.5 + 0.5 * math.sin(x / (160 + 60 * layer) + layer)) - random.randint(0, 20)))
        pts.append((w, h))
        d.polygon(pts, fill=color)
    img.save(path)


def make_pdf(path):
    """a three-page manual with a text layer and bookmarks (hand-written PDF)"""
    pages = [
        ('Weather Station Manual', ['Version 1.1', '', 'This manual explains how to wire, calibrate and run', 'the weather station.', '',
                                    'Contents', '  1. Wiring', '  2. Calibration', '  3. Readings']),
        ('1. Wiring', ['Connect the sensors to the 3.3 V supply and to ground.', 'Temperature and humidity share one data line.',
                       'The barometer uses the I2C bus (SDA, SCL).', '', 'Keep the cables shorter than 2 metres.']),
        ('2. Calibration', ['Place the station next to a reference thermometer.', 'Wait ten minutes, then compare the readings.',
                            'Enter the difference in config.json as an offset.', '', '3. Readings',
                            'Readings are written to data/readings.csv every minute.']),
    ]
    objs = []
    def add(s): objs.append(s); return len(objs)
    font = add('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>')
    bold = add('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>')
    pages_id = len(objs) + 1 + 2 * len(pages) + 1 + len(pages) + 1   # placeholder fixed below
    page_ids, content_ids = [], []
    for title, lines in pages:
        ops = ['BT /F2 24 Tf 72 720 Td (%s) Tj ET' % title, '0.2 0.4 0.8 RG 2 w 72 705 m 540 705 l S']
        y = 670
        for l in lines:
            ops.append('BT /F1 13 Tf 72 %d Td (%s) Tj ET' % (y, l.replace('(', '\\(').replace(')', '\\)')))
            y -= 22
        stream = '\n'.join(ops)
        content_ids.append(add('<< /Length %d >>\nstream\n%s\nendstream' % (len(stream), stream)))
        page_ids.append(add(None))
    pages_obj = add(None)
    outline_items = []
    outlines = add(None)
    for i, (title, _) in enumerate(pages):
        outline_items.append(add(None))
    catalog = add('<< /Type /Catalog /Pages %d 0 R /Outlines %d 0 R /PageMode /UseOutlines >>' % (pages_obj, outlines))
    for pid, cid in zip(page_ids, content_ids):
        objs[pid - 1] = ('<< /Type /Page /Parent %d 0 R /MediaBox [0 0 612 792] /Contents %d 0 R '
                         '/Resources << /Font << /F1 %d 0 R /F2 %d 0 R >> >> >>' % (pages_obj, cid, font, bold))
    objs[pages_obj - 1] = '<< /Type /Pages /Kids [%s] /Count %d >>' % (' '.join('%d 0 R' % p for p in page_ids), len(page_ids))
    objs[outlines - 1] = '<< /Type /Outlines /First %d 0 R /Last %d 0 R /Count %d >>' % (outline_items[0], outline_items[-1], len(outline_items))
    for i, oid in enumerate(outline_items):
        s = '<< /Title (%s) /Parent %d 0 R /Dest [%d 0 R /XYZ 0 792 0]' % (pages[i][0], outlines, page_ids[i])
        if i > 0: s += ' /Prev %d 0 R' % outline_items[i - 1]
        if i < len(outline_items) - 1: s += ' /Next %d 0 R' % outline_items[i + 1]
        objs[oid - 1] = s + ' >>'
    out = b'%PDF-1.4\n'
    offsets = []
    for i, o in enumerate(objs):
        offsets.append(len(out))
        out += ('%d 0 obj\n%s\nendobj\n' % (i + 1, o)).encode('latin-1')
    xref = len(out)
    out += ('xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1)).encode()
    for off in offsets: out += ('%010d 00000 n \n' % off).encode()
    out += ('trailer\n<< /Size %d /Root %d 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs) + 1, catalog, xref)).encode()
    open(path, 'wb').write(out)


def main(root):
    for rel, text in FILES.items():
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'w', encoding='utf-8', newline='\r\n').write(text)
    os.makedirs(os.path.join(root, 'images'), exist_ok=True)
    os.makedirs(os.path.join(root, 'docs'), exist_ok=True)
    make_png(os.path.join(root, 'images', 'sunset.png'))
    make_pdf(os.path.join(root, 'docs', 'manual.pdf'))
    print('demo folder:', root)

if __name__ == '__main__':
    main(sys.argv[1])
