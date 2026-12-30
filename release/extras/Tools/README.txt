cfgtxt - Directory Opus 4 configuration as editable text   (python3 version for Linux/PC; native Amiga version: CfgTxt, below)

  python3 -I cfgtxt.py dump  DirectoryOpus.CFG  DirectoryOpus.cfgtxt     binary -> text
  python3 -I cfgtxt.py build DirectoryOpus.cfgtxt  NewDirectoryOpus.CFG  text -> binary
  python3 -I cfgtxt.py check DirectoryOpus.CFG                            dump + build + compare (should print ROUND TRIP OK)

TRY IT WITH YOUR OWN CONFIG:  copy your S:DirectoryOpus.CFG somewhere else (the original is not touched), run "check" on it and "dump" it; you can
edit the text, build a new .CFG and load that in Directory Opus (keep your original!).
Text format: [config] has every setting of the config structure (all-zero padding fields are left out); [menu N] / [drive N] / [button B.N] are the
non-blank slots (blank slots are left out and come back as blank); [filetype] and [hotkey] blocks follow the order in the file.  Strings are "quoted",
\xNN is a byte in hex (filetype patterns contain control bytes).  Lines starting with ; are comments.
Only configuration version 10022 is handled (the current one).  The offsets come from cfglayout.json (generated from config.h by gen-cfglayout.py).
sample_DirectoryOpus.cfgtxt is the dump of the sample configuration from the Directory Opus 4.18 sources (round trip verified).


NATIVE AMIGA TOOL (EXPERIMENTAL):  CfgTxt   (same text format as the Python version)
    CfgTxt DUMP   S:DirectoryOpus.CFG  RAM:test.cfgtxt        binary -> text
    CfgTxt BUILD  RAM:test.cfgtxt  RAM:new.CFG                text -> binary (nothing is written if the text has errors; the line numbers are shown)
    CfgTxt VERIFY S:DirectoryOpus.CFG                         dump -> parse -> dump again and compare (prints VERIFY OK)
Suggested first test: CfgTxt DUMP on the sample (or your own) config, compare the result with the text the Python tool made
(sample_DirectoryOpus.cfgtxt must be byte-identical for the sample config), then VERIFY, then BUILD the text again and load the new .CFG in a
SEPARATE test drawer of Directory Opus (keep your own configuration safe!).
