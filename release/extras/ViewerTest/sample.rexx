/* ARexx sample */
parse arg name
if name = '' then say "no name"
else do i=1 to 3
  say 'Hello' name i
end
