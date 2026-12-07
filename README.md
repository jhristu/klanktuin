# Klanktuin

Standalone Dutch phonics firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.75.

Install ESP-IDF 5.5.5 and create the pinned Python environment:

```sh
python3 -m venv .venv
.venv/bin/pip install -r tools/requirements.txt
bash idf.sh build
.venv/bin/python tools/test_host.py
```
