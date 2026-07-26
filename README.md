# Pomodoro-Timer---Win32-API

**Only executable and compilable on Windows.**

Build Command : <code>windres app.rc -O coff -o app_res.o
g++ pomodoro.cpp app_res.o -o pomodoro.exe -mwindows -static -municode -lgdi32 -luser32 -lgdiplus -lcomctl32</code>
