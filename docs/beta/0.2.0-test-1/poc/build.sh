#!/bin/sh
# Puts the three parts into the one page that is published.
cd "$(dirname "$0")" && { cat p1.html; echo '<script>'; cat p2.js p3.js; echo '</script></body></html>'; } > groups-save-and-add.html
