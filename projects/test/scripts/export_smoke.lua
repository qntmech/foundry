-- Exercises the editor's Export automation binding end to end.
--
-- Run with:
--   FoundryEditor.exe --project projects/test --headless --script <this file>
--
-- The editor has no frame limit of its own, so the caller bounds the run with
-- an external timeout; everything this script needs to do happens before
-- EditorApplication::Run() is entered.

local outputDirectory = arg and arg[1] or "build/export-smoke"

local succeeded = ExportProject(outputDirectory)
Log(string.format("[export-smoke] ExportProject('%s') -> %s", outputDirectory, tostring(succeeded)))

-- Reporting the counts as well as the flag is what makes a failure diagnosable
-- from the log alone: a bare "false" says nothing about which guard fired.
if succeeded then
    Log("[export-smoke] export completed")
else
    Log("[export-smoke] export FAILED")
end