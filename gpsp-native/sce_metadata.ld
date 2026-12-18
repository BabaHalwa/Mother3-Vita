/* vita-elf-create appends import metadata to RX. Reserve page-aligned
 * space before the writable segment even when code nearly fills a page. */
SECTIONS {
    .vita_metadata_reserve ALIGN(0x1000) : {
        BYTE(0);
        . = . + 0x1fff;
    }
}
INSERT AFTER .eh_frame;
