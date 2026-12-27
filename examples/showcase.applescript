-- ArLeeTermy showcase: AppleScript giving orders to Termy.
-- Paste into Script Editor and click Run. It works in a new folder on the
-- Desktop, "Termy Demo", and offers to trash it at the end.

-- sends one command (or one per line) to Termy and returns what it printed
on termy(cmd)
	tell application "ArLeeTermy"
		return do script cmd
	end tell
end termy

termy("go")
if termy("go Termy Demo") is not "Termy Demo: not found" then
	display dialog "Something called Termy Demo is already here. Move it away, then run this again." buttons {"OK"} default button 1
	return
end if
termy("folder Termy Demo")
termy("go Termy Demo")

-- 1. read Termy's report and pick out a few lines
set summary to ""
repeat with oneLine in paragraphs of termy("info")
	set t to oneLine as string
	if t starts with "Computer" or t starts with "System  " or t starts with "Processor" or t starts with "Memory  " then
		set summary to summary & t & return
	end if
end repeat
display dialog "Termy says this Mac is:" & return & return & summary buttons {"Next"} default button 1

-- 2. write a text file and read it back
termy("file Diary")
termy("select Diary")
termy("tell Started " & ((current date) as string))
termy("tell Written by AppleScript.")
set diary to termy("ask")
display dialog "Diary now says:" & return & return & diary buttons {"Next"} default button 1

-- 3. make a Termy script, then run it
termy("file hello.sarge")
termy("select hello.sarge")
termy("tell $sarge")
termy("tell $beep")
termy("tell $say Hello from a Sarge script!")
termy("tell $end")
set sargeSaid to termy("start hello.sarge")
display dialog "The Sarge script said:" & return & return & sargeSaid buttons {"Next"} default button 1

-- 4. tidy up: file the Diary away, then find it
termy("folder Archive")
termy("select Diary")
termy("move Archive")
termy("select")
set found to termy("find Diary")
termy("go")
display dialog "Termy filed the Diary and found it again:" & return & return & (paragraph 1 of found) buttons {"Next"} default button 1

-- 5. answer a yes or no question
set choice to button returned of (display dialog "Put Termy Demo in the Trash?" buttons {"Keep It", "Trash It"} default button 1)
if choice is "Trash It" then
	termy("select Termy Demo")
	set trashSaid to termy("trash")
	if trashSaid ends with "(y/n) " then set trashSaid to termy("y")
	display dialog trashSaid buttons {"Done"} default button 1
end if
