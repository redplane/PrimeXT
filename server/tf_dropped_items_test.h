/*
tf_dropped_items_test.h - tf_test_dropclean (Tactical Force P15bd.1), test build only
*/
#pragma once
#ifndef TF_DROPPED_ITEMS_TEST_H
#define TF_DROPPED_ITEMS_TEST_H
#ifdef TF_DEV_TESTS
void TF_DroppedItems_TestFrame( void );	// advances the running tf_test_dropclean steps (one per frame, 0.2 s apart)
#endif
#endif
