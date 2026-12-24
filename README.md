# 🖥️ NetWatch-Remote-Computer-Monitoring-System

A Windows app (C++ / Win32) where a **server dashboard** collects PC information from **clients** after they agree to share it. 📡

📢 My Communication

[🎬 Watch video on LinkedIn]

https://lnkd.in/p/eBW_EKeC

<img width="1920" height="1023" alt="server png" src="https://github.com/user-attachments/assets/48566572-4d17-4ad2-a78c-e07cc134cc41" />

## ✨ Features

* 🔐 Password Hashing (SHA-256)
* 🆔 Unique Device ID
* ✅ User Consent
* 📋 Live Device List
* 🔎 Search & Filter
* 🗑️ Delete Device
* 🗄️ Device Database
* 📜 Event Log
* 📑 Excel Export
* 🔌 Custom Port
* 🎨 Rounded UI

## 🛠️ Technologies

* 💻 C++
* 🪟 Win32 API
* 🌐 Winsock2
* 🔐 Windows CNG (bcrypt)
* 🎨 GDI+
* 🧾 Windows Registry

## 📁 Project Structure

```
NetWatch/
├── NetWatchServer/
│   ├── server.cpp     # Server logic
│   ├── Common.h       # Shared code
│   ├── devices.db     # Device database
│   └── log.csv        # Event log
└── NetWatchClient/
    └── client.cpp     # Client logic
```
