"""Static-pose adapter for MW3DS particle shape extraction."""


def loop_flipbook(archive, nif, block_index):
    """Disable MW3DS's animated particle flipbooks in the static PSP cell bake.

    The reused ``particle_shape`` helper imports this function even when its
    ``loops`` option is false. Cell actors are baked with that option disabled,
    so a generated flipbook is neither requested nor representable in PMS1.
    """
    del archive, nif, block_index
    return None
