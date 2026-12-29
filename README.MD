# QBeam – Website File Monitoring and Deployment Not just a tool for web development, Think Further !! 

### Keep reading 

You are just about to find out just how many risks there are in that now very small world
when engaging or transferring informations across the net or network IT or otherwise 

### Question this in Depth

"How many are being falsely accused and are now sitting inside due to issues hat could have
been solved along time ago !!"

Question management question the justice system , question the depth of investigations where failing to pay attention
to fine detail, the number of backdoors into a networks, number of loopholes left wide open which are leading to 
gross miscarriages of justice


## The Tools that you never have when you need them most ## 

Working on huge sites is hard enough without trying to remember which pages, which style sheets which images 
you altered, created, adjusted and with this in mind and some 52 pages of pure pure php, database creation 
css, JavaScript and just about every technology that you will use even with Artificial intelligence you will still
struggle like mad to commit to memory

All of this plus code (Hard enough as it stands  even with .I is why I have created these tools written in QT C++ 

This is an invaluable asset to have over and above which you can also use to detect network alterations of files by users 
when permissions have been denied 





**Project:** Elite Services  
**Application:** QBeam  
**Background service:** qbeamd  
**Platform:** Linux (openSUSE Tumbleweed / Debian)  
**Framework:** C++ / Qt 6  
**Database:** MariaDB

---

<p align="center">
  <img src="MainScreen.png" alt="Main Screen" />
</p>

## 1. Introduction

QBeam is a desktop application designed to simplify the monitoring and deployment of website files between a local development environment and a live web server.

Its primary purpose is to identify files that have been created, modified or deleted locally, maintain a record of those changes, and allow the user to select and upload the appropriate files to the live website.

QBeam is designed to provide greater control over website updates by allowing the user to review changes before they are deployed.

Rather than manually identifying which files need uploading, QBeam maintains a database-backed record of file activity.

## 2. Main Components

QBeam consists of two principal applications that work together.

### QBeam Desktop Application

The desktop application provides the graphical user interface.

Its responsibilities include:

- Displaying files detected by the monitoring service.
- Identifying new and modified files.
- Reviewing pending changes.
- Selecting files for upload.
- Browsing the remote website.
- Downloading files from the live server.
- Recording successful transfers.

### qbeamd – Background File Monitoring Service

qbeamd is a background service responsible for monitoring the local website project.

It periodically scans the configured project directory and records changes in the MariaDB database.

It identifies:

- New files.
- Modified files.
- Deleted files.

The service operates independently of the QBeam desktop application, allowing monitoring to continue when the graphical application is closed.

## 3. How the Components Work Together

QBeam and qbeamd communicate through a shared MariaDB database.

The general process is:

1. The developer makes changes to the local website.
2. qbeamd detects those changes during its periodic scan.
3. The changes are recorded in MariaDB.
4. QBeam reads the database and displays the pending files.
5. The user reviews and selects the files to upload.
6. QBeam uses lftp to transfer the selected files to the live website.
7. Successful transfers are recorded in the database.

## 4. System Architecture

```mermaid
flowchart TD
    A["Local Website Project"] --> B["qbeamd"]
    B --> C[("MariaDB Database")]
    C --> D["QBeam Desktop Application"]
    D --> E["lftp Transfer Utility"]
    E <-->|"FTP / TLS"| F["Live Website"]
    D --> C
```

## 5. Technology

The project uses the following technologies:

| Technology | Purpose |
|---|---|
| C++ | Application development |
| Qt 6 | Desktop graphical interface |
| CMake | Build configuration |
| MariaDB | File monitoring and transfer records |
| lftp | FTP file transfers |
| systemd | Background service management |
| Mermaid | Technical diagrams and documentation |

## 6. Target Operating Systems

The current installation scripts provide support for:

- openSUSE Tumbleweed
- Debian Linux

An MSYS2 setup script is also included in the source archive.

The background service uses systemd user services on Linux.

## 7. Background Service Management

The qbeamd service can be controlled from a terminal.

Check its status:

```bash
systemctl --user status qbeamd
```

Start the service:

```bash
systemctl --user start qbeamd
```

Stop the service:

```bash
systemctl --user stop qbeamd
```

Restart the service:

```bash
systemctl --user restart qbeamd
```

View its activity log:

```bash
journalctl --user -u qbeamd -f
```

## 8. Building the Application

The main application and background service have separate CMake build configurations.

Build QBeam:

```bash
cd ~/QBeam
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Build qbeamd:

```bash
cd ~/QBeam/qbeamd
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## 9. Project Documentation

This introductory document will be expanded into a complete technical and user manual.

Future documentation will include:

- Detailed installation instructions.
- Application configuration.
- File watcher operation and database interaction.
- Source-code explanations.
- Class diagrams.
- Process flowcharts.
- Mermaid sequence diagrams.
- FTP configuration and transfer procedures.
- Service installation and removal.
- Troubleshooting.
- Security considerations.

## 10. Project Objective

The overall objective of QBeam is to provide a reliable, controlled and understandable method of managing website changes between local development and live hosting.

By separating file monitoring from file deployment, QBeam allows the developer to maintain a continuous record of local changes while retaining control over exactly which files are published to the live website.

---

**QBeam – Monitor, Review and Deploy.**
**Watch for Updates to this later more work to be done**

[GitHub](https://github.com) | [Facebook](https://facebook.com) | [Instagram](https://instagram.com) | [Homepage](https://x10host.com) | [Threads](https://threads.com)

