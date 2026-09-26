# Custom FindZLIB module that resolves to the in-tree (vendored) zlib that is
# built via add_subdirectory(3rdparty/zlib). Without this, libtiff's
# find_package(ZLIB) fails to locate the vendored zlib, disabling Deflate
# support and causing Deflate-compressed TIFFs to fail to decode (black image).

if(TARGET ZLIB::ZLIB)
	set(ZLIB_FOUND TRUE)

	# Expose the include directory from the vendored target so consumers that
	# read ZLIB_INCLUDE_DIRS keep working.
	get_target_property(_zlib_aliased ZLIB::ZLIB ALIASED_TARGET)
	if(_zlib_aliased)
		set(_zlib_target ${_zlib_aliased})
	else()
		set(_zlib_target ZLIB::ZLIB)
	endif()

	get_target_property(_zlib_includes ${_zlib_target} INTERFACE_INCLUDE_DIRECTORIES)
	if(_zlib_includes)
		set(ZLIB_INCLUDE_DIRS ${_zlib_includes})
		set(ZLIB_INCLUDE_DIR ${_zlib_includes})
	endif()

	set(ZLIB_LIBRARIES ZLIB::ZLIB)
	set(ZLIB_LIBRARY ZLIB::ZLIB)

	unset(_zlib_aliased)
	unset(_zlib_target)
	unset(_zlib_includes)
else()
	# Fall back to the stock module if the vendored target is unavailable.
	include(${CMAKE_ROOT}/Modules/FindZLIB.cmake)
endif()
