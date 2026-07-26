# Pomodoro-Timer---Win32-API

**Only executable and compilable on Windows.**

Build Command : <code>windres app.rc -O coff -o app_res.o
g++ pomodoro.cpp app_res.o -o pomodoro.exe -mwindows -static -municode -lgdi32 -luser32 -lgdiplus -lcomctl32</code>

<img width="316" height="283" alt="image" src="https://github.com/user-attachments/assets/adde75a8-1131-4878-940f-f66117c3a69b" />
