#ifndef TEST_TEMPLATE_H
#define TEST_TEMPLATE_H

/*
   Unity Test Lifecycle

   Unity calls setUp before each test function and tearDown after each test
   function.
*/

/*
   setUp - Initialize the shared emulator state before each test.
*/
void setUp (void);

/*
   tearDown - Release resources allocated for the current test.
*/
void tearDown (void);

#endif /* TEST_TEMPLATE_H */