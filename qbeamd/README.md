# QBeam folder watcher (qbeamd)

Records every file under `/home/mark/eliteprojects.x10host.com` in the MariaDB
table `FTPUploads.files`. Run these steps as `mark`, not with sudo.

## 1. Install the packages

openSUSE Tumbleweed:

    sudo zypper install gcc-c++ cmake 'cmake(Qt6Core)' 'cmake(Qt6Sql)' qt6-sql-mysql mariadb mariadb-client unzip

Debian:

    sudo apt-get update
    sudo apt-get install g++ cmake make qt6-base-dev libqt6sql6-mysql mariadb-server mariadb-client unzip

## 2. Start MariaDB and set the root password

    sudo systemctl enable --now mariadb
    sudo mariadb

At the MariaDB prompt, with your own password:

    ALTER USER 'root'@'localhost'
      IDENTIFIED VIA mysql_native_password USING PASSWORD('your-password')
      OR unix_socket;
    exit

## 3. Test run

    unzip qbeam-service.zip
    cd qbeamd
    bash install.sh

Enter the root password when asked. Wait for "Test scan OK."
Answer N for now if you only want the test.

## 4. Check the table

    mariadb -u root -p FTPUploads -e "SELECT FileName, Status, DateAltered, TimeAltered FROM files ORDER BY DateAltered DESC, TimeAltered DESC LIMIT 20"

Edit or add a file in the website folder, then scan again and re-run the query:

    read -rsp "Password: " QBEAM_DB_PASS; echo
    QBEAM_DB_PASS="$QBEAM_DB_PASS" ./build/qbeamd --once

## 5. Run it in the background

Run `bash install.sh` again and answer y. Then:

    systemctl --user status qbeamd        # is it running?
    journalctl --user -u qbeamd -f        # live messages (Ctrl+C to leave)
    systemctl --user restart qbeamd
    systemctl --user disable --now qbeamd # stop and turn off

To keep it running while you are logged out:

    sudo loginctl enable-linger mark

## Problems

- "Access denied": repeat step 2. If the service is installed, run install.sh
  again to save the new password.
- "Driver not loaded": the Qt MariaDB plugin from step 1 is missing.
- "Folder not found": check the website folder path.
