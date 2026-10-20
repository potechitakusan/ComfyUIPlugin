@rem Add your Python directory to PATH when using the legacy converter.
cd %~dp0
echo python.exe bmp_to_png.py %1 >> debuglog_py.txt
python.exe bmp_to_png.py %1 >> debuglog_py.txt 2>&1
