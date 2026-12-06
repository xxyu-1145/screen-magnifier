import _test_profile  # noqa: F401 -- isolate APPDATA before importing the harness

import ctypes as c
import ctypes.wintypes as w
import unittest
from unittest.mock import patch

import verify_v120 as h

h.u.RegisterClipboardFormatW.argtypes=[w.LPCWSTR]
h.u.RegisterClipboardFormatW.restype=w.UINT


class ClipboardPreservationTests(unittest.TestCase):
    def unsafe(self, formats):
        # Pre-fix behavior has no transport guard; fail at runtime, not import.
        return getattr(h,'_clipboard_transport_formats',lambda _:[])(formats)

    def test_data_object_is_not_portable_global_memory(self):
        ident=h.u.RegisterClipboardFormatW('DataObject')
        self.assertTrue(ident)
        self.assertTrue(self.unsafe([ident,13,8]))

    def test_ole_private_transport_is_not_portable_global_memory(self):
        ident=h.u.RegisterClipboardFormatW('Ole Private Data')
        self.assertTrue(self.unsafe([ident]))

    def test_native_text_and_image_formats_remain_supported(self):
        self.assertFalse(self.unsafe([1,2,7,8,13,16,17]))

    def test_ordinary_registered_payload_is_not_blanket_rejected(self):
        ident=h.u.RegisterClipboardFormatW('Magnifier safe clipboard guard fixture')
        self.assertFalse(self.unsafe([ident,13]))

    def test_snapshot_refuses_opaque_transport_before_ole_or_data_reads(self):
        ident=h.u.RegisterClipboardFormatW('DataObject')
        with patch.object(h,'_clipboard_formats',return_value=[ident,13]), \
             patch.object(h.ole,'OleGetClipboard',side_effect=AssertionError('unsafe OLE read')), \
             patch.object(h.u,'GetClipboardData',side_effect=AssertionError('unsafe data read')):
            snapshot,error=h.snapshot_clipboard()
        self.assertIsNone(snapshot)
        self.assertIn('OLE',error)

    def test_snapshot_refuses_failed_enumeration_before_native_reads(self):
        with patch.object(h,'_clipboard_formats',return_value=None), \
             patch.object(h.ole,'OleGetClipboard',side_effect=AssertionError('unsafe OLE read')):
            snapshot,error=h.snapshot_clipboard()
        self.assertIsNone(snapshot)
        self.assertTrue(error)

    def test_native_snapshot_does_not_create_or_replay_ole_transport(self):
        payload='Synthetic clipboard fixture'.encode('utf-16-le')+b'\0\0'
        handle=h.k.GlobalAlloc(h.GMEM_MOVEABLE,len(payload))
        self.assertTrue(handle)
        pointer=h.k.GlobalLock(handle)
        self.assertTrue(pointer)
        c.memmove(pointer,payload,len(payload))
        h.k.GlobalUnlock(handle)
        try:
            with patch.object(h,'_clipboard_formats',return_value=[13]), \
                 patch.object(h.u,'OpenClipboard',return_value=True), \
                 patch.object(h.u,'CloseClipboard',return_value=True), \
                 patch.object(h.u,'EnumClipboardFormats',side_effect=[13,0]), \
                 patch.object(h.u,'GetClipboardData',return_value=handle), \
                 patch.object(h.ole,'OleGetClipboard',side_effect=AssertionError('native snapshot must not synthesize OLE metadata')):
                snapshot,error=h.snapshot_clipboard()
            self.assertEqual(error,'')
            self.assertEqual(snapshot['formats'],[13])
            self.assertEqual(snapshot['entries'][0]['data'],payload)
            self.assertFalse(snapshot['ole_fallback'])
        finally:
            h.k.GlobalFree(handle)

    def test_snapshot_rechecks_transport_after_opening_clipboard(self):
        ident=h.u.RegisterClipboardFormatW('DataObject')
        with patch.object(h,'_clipboard_formats',return_value=[13]), \
             patch.object(h.u,'OpenClipboard',return_value=True), \
             patch.object(h.u,'CloseClipboard',return_value=True), \
             patch.object(h.u,'EnumClipboardFormats',side_effect=[13,ident,0]), \
             patch.object(h.ole,'OleGetClipboard',side_effect=AssertionError('unsafe OLE read')), \
             patch.object(h.u,'GetClipboardData',side_effect=AssertionError('clipboard changed to unsafe transport')):
            snapshot,error=h.snapshot_clipboard()
        self.assertIsNone(snapshot)
        self.assertIn('OLE',error)


if __name__=='__main__':
    unittest.main()
