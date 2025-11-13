
============================>case: test_msfdatfilesrc_demux.sh <========================
msfdatfilesrc
    |
    v
msfdatdemux (name=demux)
    |
    +-- [条件1] src_params --> queue --> fakesink (params_sink) [仅当 OUTPUT_PARAMS=true]
    |
    +-- [条件2] src_channel_p --> queue --> fakesink (channel_p_sink) [仅当 OUTPUT_CHANNEL_P=true]
    |
    +-- [条件3] src_channel_c --> queue --> fakesink (channel_c_sink) [仅当 OUTPUT_CHANNEL_C=true]
