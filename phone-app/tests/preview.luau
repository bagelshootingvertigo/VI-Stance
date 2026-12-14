-- Prints the sprites the app draws into the phone's display on each page (for tests/preview.sh).
__load_script("tests\\stance_test.luau", setmetatable({ DUMP = true }, { __index = _G }))()
