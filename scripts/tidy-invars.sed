# SPDX-License-Identifier: GPL-2.0-only
# Make SeaHorn's --show-invars output easier to read (make invars).
# The ghost globals live in memory, so SeaHorn prints them as array reads
# select(memory, address); this prints their names instead.
s/select([^,()]*, [a-z_]*@%\{0,1\}of_refs)/refs/g
s/select([^,()]*, [a-z_]*@%\{0,1\}of_devres_refs)/devres_refs/g
s/select([^,()]*, [a-z_]*@%\{0,1\}of_watched)/W/g
s/main@%//g
s/(-1\*\([A-Za-z_.][A-Za-z_.0-9]*\))/-\1/g
s/(-1\*\(select([^()]*)\))/-\1/g
s/+-/ - /g
