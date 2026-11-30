# Copies every examples/**/*.cpp of wood and of every template under templates/ to ${WOOD_DOC_EXAMPLES_OUT}, by its path
# under its examples folder, without the trailing
#   /*
#   |||||||| DESCRIPTION ||||||||
#   ...
#   */
# block (description, directory and build lines), so `\include` on a docs page shows the program alone.
# The build lines are shown once, on the Examples page. Run by the wood_doc_examples target, before every docs build.
file(GLOB WOOD_EXAMPLES_DIRS LIST_DIRECTORIES true ${WOOD_SOURCE_DIR}/examples ${WOOD_SOURCE_DIR}/templates/*/examples)
foreach(examples_dir IN LISTS WOOD_EXAMPLES_DIRS)
    file(GLOB_RECURSE WOOD_EXAMPLE_FILES RELATIVE ${examples_dir} ${examples_dir}/*.cpp)
    foreach(example IN LISTS WOOD_EXAMPLE_FILES)
        file(READ ${examples_dir}/${example} text)
        string(FIND "${text}" "/*\n|||||||| DESCRIPTION" footer_start)
        if(footer_start EQUAL -1)
            string(FIND "${text}" "/*\r\n|||||||| DESCRIPTION" footer_start)
        endif()
        if(NOT footer_start EQUAL -1)
            string(SUBSTRING "${text}" 0 ${footer_start} text)
            string(REGEX REPLACE "[\r\n ]+$" "\n" text "${text}")
        endif()
        file(WRITE ${WOOD_DOC_EXAMPLES_OUT}/${example} "${text}")
    endforeach()
endforeach()
