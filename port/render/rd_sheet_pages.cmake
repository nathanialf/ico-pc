# rd_sheet_pages.cmake: the menu text's pages of strip scale 3, baked on the tile-based classes
# where the free memory allows (rd_sheet_pages.c, rd_sheet_pages.h; docs/port/SHADERS.md, "The 3x
# bake").  Its tests are rd_sheet_bake (the texels, the room's rule) and rd_pixel (the pages
# through both shaders, with room, without and unknown), whose programs stand above.
target_sources(ico_render PRIVATE rd_sheet_pages.c)
