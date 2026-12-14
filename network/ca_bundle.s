.section .rodata
.balign 16
.global gjtec_ca_bundle_start
gjtec_ca_bundle_start:
.incbin "third_party/curl-ca/cacert.pem"
.byte 0
.global gjtec_ca_bundle_end
gjtec_ca_bundle_end:

.section .note.GNU-stack,"",@progbits
