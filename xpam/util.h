/*
Copyright (c) 2013, cen (imbacen@gmail.com)
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met: 

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer. 
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution. 
   
THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#ifndef UTIL_H
#define UTIL_H

#ifndef QUAZIP_STATIC
    #define QUAZIP_STATIC
#endif

#include "QMessageBox"
#include "QRegularExpression"
#include "Windows.h"
#include "Psapi.h"
#include "quazip.h"
#include "quazipfile.h"
#include "config.h"

#pragma comment(lib, "Psapi.lib")

namespace Util {
    inline QString getLastErrorMsg() {
        LPWSTR bufPtr = NULL;
        DWORD err = GetLastError();
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                       FORMAT_MESSAGE_FROM_SYSTEM |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                       NULL, err, 0, (LPWSTR)&bufPtr, 0, NULL);
        const QString result =
            (bufPtr) ? QString::fromUtf16((const char16_t*)bufPtr).trimmed() :
                       QString("Unknown Error %1").arg(err);
        LocalFree(bufPtr);
        return result;
    }

    inline void msgbox(QString q) {
        QMessageBox msgBox;
        msgBox.setText(q);
        msgBox.exec();
    }


    inline bool isRunning(QString pName) {
        unsigned long aProcesses[1024], cbNeeded, cProcesses;
        if(!EnumProcesses(aProcesses, sizeof(aProcesses), &cbNeeded))
            return false;

        cProcesses = cbNeeded / sizeof(unsigned long);
        for(unsigned int i = 0; i < cProcesses; i++)
        {
            if(aProcesses[i] == 0)
                continue;

            HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, 0, aProcesses[i]);
            wchar_t buffer[MAX_PATH];
            GetModuleBaseName(hProcess, 0, buffer, sizeof(buffer)/sizeof(wchar_t));
            CloseHandle(hProcess);

            std::wstring tmp(buffer); //process base name

            if(tmp==pName.toStdWString()) {
                return true;
            }
        }
        return false;
    }

    inline QString getMiddleParam(QStringList list)
    {
        list.pop_front();
        list.pop_back();
        return list.join(" ");
    }

    //Update bundles disambiguate same-named files with a trailing marker: ".126", ".128"
    //and ".129" pick the variant belonging to that W3 version, ".w3" marks a game folder
    //copy whose plain name would collide with another file in the bundle (w3l ships an x86
    //zlib1.dll next to the client x64 one). The marker is part of the shipped file name, so
    //it has to come off the name the file is installed under. Longer markers are tested
    //first so ".w3" never shortens a name that actually ends in a version marker.
    inline QString stripVariantSuffix(const QString &fileName)
    {
        static const QStringList markers {".126", ".128", ".129", ".w3"};
        foreach (const QString &marker, markers) {
            if (fileName.endsWith(marker)) {
                return fileName.left(fileName.length()-marker.length());
            }
        }
        return fileName;
    }

    inline QString fromCamelCase(const QString &s)
    {
        static QRegularExpression regExp1 {"(.)([A-Z][a-z]+)"};
        static QRegularExpression regExp2 {"([a-z0-9])([A-Z])"};

        QString result = s;
        result.replace(regExp1, "\\1_\\2");
        result.replace(regExp2, "\\1_\\2");

        return result.toLower();
    }

    inline QString toCamelCase(const QString& s)
    {
        QStringList parts = s.split('_', Qt::SkipEmptyParts);
        for (int i=1; i<parts.size(); ++i)
            parts[i].replace(0, 1, parts[i][0].toUpper());

        return parts.join("");
    }
}

#endif //UTIL_H
