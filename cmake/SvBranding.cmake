# Product branding (D-07, ADR-0007). Change these values to rename the product; nothing else in the
# code base names the product directly. The data-folder name decides where user data lives, so
# changing it later needs a one-off move of the old folder (handled by a future migration step).
set(SV_PRODUCT_NAME      "SONIC-VAULT"               CACHE STRING "Product name shown to the user")
set(SV_COMPANY_NAME      "Twisted Genetics"          CACHE STRING "Developer identity")
set(SV_BUNDLE_ID         "uk.co.twistedgenetics.sonicvault" CACHE STRING "macOS bundle identifier")
set(SV_DATA_FOLDER_NAME  "SONIC-VAULT"               CACHE STRING "Folder name under Application Support")
set(SV_EXECUTABLE_NAME   "SonicVault"                CACHE STRING "Executable / bundle file name")
# The build's name beside its version (D-51: "SONIC-VAULT 0.2.0 Integrated Beta Test 1"): About This Build, What
# Works in This Build, the disk image's file name and read-me (CI's DMG step reads this line). Not a cache variable,
# so a build directory configured earlier picks up a new name.
set(SV_BUILD_NAME        "Integrated Beta Test 1")
