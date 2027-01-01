
#pike __REAL_VERSION__
#require constant(Msql.msql)

//! Connection to an mSQL server, for use with the generic SQL
//! interface. See @[Msql.msql] for the methods.
//!
//! @seealso
//!   @[Sql.Sql()], @[Msql]

// Cannot dump this since the #require check may depend on the
// presence of system libs at runtime.
optional constant dont_dump_program = 1;

//!
inherit Msql.msql;
