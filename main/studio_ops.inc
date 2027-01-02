/* Shared owner catalog for firmware and the desktop dispatcher replay. */
    STUDIO_OP(0,"panel-view",EG_MGMT_PERIPHERALS,EG_MGMT_READ),
    STUDIO_OP(1,"panel-edit",EG_MGMT_PERIPHERALS,EG_MGMT_WRITE),
#ifdef EG_BUILD_HAS_STORAGE
    STUDIO_OP(2,"panel-files",EG_MGMT_STORAGE,EG_MGMT_READ),
    STUDIO_OP(3,"panel-transfer",EG_MGMT_STORAGE,EG_MGMT_WRITE),
#endif
