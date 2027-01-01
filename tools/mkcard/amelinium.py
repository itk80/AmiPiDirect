# SPDX-License-Identifier: MPL-2.0
"""IconX installer adapted from AmiPi603 apps/amelinium/Install-Amelinium (MPL-2.0).
The browser is downloaded separately. Refresh the digest after reviewing a new release.
"""
SHA256 = '0e471c2d1d7a26ab631e2f33733fa1a748a9f2c632fc46218dd2f2d729bf2f30'
INSTALL = f"""; SPDX-License-Identifier: MPL-2.0
; $VER: Install-Amelinium 1.2 (01.01.2027)
FailAt 21
Echo "Amelinium for AmigaOS 4 by Pawel (Juen) Nowak"
Echo "Download from Aminet to RAM: (105 MiB). Install into SYS:Amelinium."
If EXISTS SYS:Amelinium
  Echo "SYS:Amelinium already exists. Use the browser updater or move the drawer first."
  Skip done
EndIf
If EXISTS RAM:Direct-Amelinium.part
  Echo "Move RAM:Direct-Amelinium.part first."
  Skip done
EndIf
If EXISTS RAM:Direct-Amelinium.lha
  Echo "Move RAM:Direct-Amelinium.lha first."
  Skip done
EndIf
Which >NIL: Python
If WARN
  Echo "Install Python from the AmigaOS disc first."
  Skip done
EndIf
Which >NIL: LhA
If WARN
  Echo "Install LhA from the AmigaOS disc first."
  Skip done
EndIf
Ask "Download, verify and install Amelinium now?"
If NOT WARN
  Skip done
EndIf
Echo "Downloading and verifying the archive..."
Python -c "import urllib,hashlib,os; p='RAM:Direct-Amelinium.part'; urllib.urlretrieve('http://ftp.fau.de/aminet/comm/www/Amelinium.lha',p); f=open(p,'rb'); h=hashlib.sha256(); list(map(h.update,iter(lambda:f.read(65536),''))); f.close(); h.hexdigest()=='{SHA256}' and os.rename(p,'RAM:Direct-Amelinium.lha')"
If NOT EXISTS RAM:Direct-Amelinium.lha
  Echo "Download or SHA-256 verification failed. Check the network and installer version."
  Skip cleanup
EndIf
LhA >NIL: t RAM:Direct-Amelinium.lha
If WARN
  Echo "Archive integrity check failed."
  Skip cleanup
EndIf
MakeDir SYS:Amelinium
If WARN
  Echo "Cannot create SYS:Amelinium."
  Skip cleanup
EndIf
LhA >NIL: x RAM:Direct-Amelinium.lha #?_OS4#? #?.txt #?.readme #?.html pdfjs/#? Catalogs/#? SYS:Amelinium/
If WARN
  Echo "Extraction failed. Inspect SYS:Amelinium before retrying."
  Skip cleanup
EndIf
If EXISTS SYS:Amelinium/Amelinium_OS4
  Echo "Start SYS:Amelinium/Amelinium_OS4. HTTPS browsing requires AmiSSL."
Else
  Echo "Amelinium_OS4 was not found. Check SYS:Amelinium."
EndIf
Lab cleanup
If EXISTS RAM:Direct-Amelinium.part
  Delete >NIL: RAM:Direct-Amelinium.part
EndIf
If EXISTS RAM:Direct-Amelinium.lha
  Delete >NIL: RAM:Direct-Amelinium.lha
EndIf
Lab done
Wait 6
""".encode('ascii')
