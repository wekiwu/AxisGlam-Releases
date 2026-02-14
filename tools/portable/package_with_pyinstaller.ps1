# Helper: create a single-file exe using PyInstaller
# Run on a machine with Python 3.8+ installed

python -m pip install --upgrade pip
python -m pip install pyinstaller
pyinstaller --onefile --name serial_tcp_proxy serial_tcp_proxy.py
# Result: dist\serial_tcp_proxy.exe
