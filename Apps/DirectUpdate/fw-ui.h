/* SPDX-License-Identifier: MPL-2.0 */
enum { TITLE, STATE, CHOOSE, FILE_NAME, HASH, ONLINE, FETCH, DU_IMPORT, ROLL, ARCH,
       VERIFY, QUIT, FW_TITLE, FW_INFO, FW_BACKUP, FW_VERIFY, FW_PREVIOUS,
       FW_STAGE, FW_CHECK, FW_TRY, FW_COMMIT, NOTICE, DETAIL, TOTAL };
static const struct fw_op {
    const char *cmd,*done,*prompt;
} fw_ops[]={
    {"FWINFO",NULL,NULL},
    {"FWBACKUP","Copy RAM:Boot.kernel, Boot.config, Boot.root and Boot.fat to another disk before restarting.",NULL},
    {"FWVERIFY","Active file matches the release SHA-256.",NULL},
    {"FWPREVIOUS","Previous kernel saved to RAM:Boot.previous.",NULL},
    {"FWSTAGE","Trial saved. Use Check trial next.",
     "Back up the active kernel to another disk first.\nKeep FAT unmounted and power connected.\nWrite the trial beside the active firmware?"},
    {"FWCHECK","Trial kernel and configuration verified. Ready to try once.",NULL},
    {"FWTRY","Save work and warm reset without TFTP. Test Workbench before committing.",
     "Request one trial on the next warm reset?\nSave work and disable network boot first.\nIf the trial hangs, reset to return to the old kernel."},
    {"FWCOMMIT","Firmware accepted. Use Verify active to check the file.",
     "Make the tested firmware permanent?\nCheck storage, input and Workbench first.\nThis ends automatic fallback. Keep power connected."}
};
_Static_assert(sizeof fw_ops/sizeof *fw_ops==FW_COMMIT-FW_INFO+1,"firmware button mapping");
