file(SHA256 "${PROGRAM}" digest)
file(WRITE "${PROGRAM}.sha256" "${digest}\n")
