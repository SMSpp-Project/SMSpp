/*--------------------------------------------------------------------------*/
/*---------------------- File SMSppRunner-windows.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSppRunner on Windows, by CreateProcessW(), a Job
 * Object and a thread that reads the output [see SMSppRunner.h].
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "details/SMSppRunner.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <sstream>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

namespace fs = std::filesystem;

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace
{

using clock_type = std::chrono::steady_clock;

/// the period of the checks of the command, in milliseconds
constexpr DWORD tick = 10;

/*--------------------------------------------------------------------------*/
/// a handle, closed at the end
struct Handle {
 HANDLE h = nullptr;
 Handle( void ) = default;
 explicit Handle( HANDLE x ) : h( x == INVALID_HANDLE_VALUE ? nullptr : x ) {}
 Handle( const Handle & ) = delete;
 Handle & operator=( const Handle & ) = delete;
 ~Handle() { reset(); }
 void reset( HANDLE x = nullptr ) {
  if( h )
   CloseHandle( h );
  h = x;
  }
 };

/*--------------------------------------------------------------------------*/
/// a string of UTF-8 in UTF-16
std::wstring widened( const std::string & s ) {
 if( s.empty() )
  return( std::wstring() );
 const int n = MultiByteToWideChar( CP_UTF8 , 0 , s.data() , int( s.size() ) ,
				    nullptr , 0 );
 std::wstring w( std::size_t( n ) , L'\0' );
 MultiByteToWideChar( CP_UTF8 , 0 , s.data() , int( s.size() ) , w.data() ,
		      n );
 return( w );
 }

/// a string of UTF-16 in UTF-8
std::string narrowed( const std::wstring & w ) {
 if( w.empty() )
  return( std::string() );
 const int n = WideCharToMultiByte( CP_UTF8 , 0 , w.data() , int( w.size() ) ,
				    nullptr , 0 , nullptr , nullptr );
 std::string s( std::size_t( n ) , '\0' );
 WideCharToMultiByte( CP_UTF8 , 0 , w.data() , int( w.size() ) , s.data() ,
		      n , nullptr , nullptr );
 return( s );
 }

/*--------------------------------------------------------------------------*/
/// the argument a as CommandLineToArgvW() and the C runtime read it back:
/// in double quotes if it is empty or has a blank or a quote, where each
/// quote is preceded by a backslash, and so are the backslashes before a
/// quote or before the closing one
std::wstring quoted( const std::wstring & a ) {
 if( ( ! a.empty() ) && ( a.find_first_of( L" \t\n\v\"" ) == a.npos ) )
  return( a );
 std::wstring q = L"\"";
 for( auto it = a.begin() ; ; ++it ) {
  std::size_t bs = 0;
  for( ; ( it != a.end() ) && ( * it == L'\\' ) ; ++it )
   ++bs;
  if( it == a.end() ) {
   q.append( bs * 2 , L'\\' );
   break;
   }
  if( * it == L'"' )
   q.append( bs * 2 + 1 , L'\\' );
  else
   q.append( bs , L'\\' );
  q.push_back( * it );
  }
 q.push_back( L'"' );
 return( q );
 }

/*--------------------------------------------------------------------------*/
/// whether the extension of p is .bat or .cmd, whatever its case, which
/// CreateProcessW() runs by cmd.exe
bool batch( const fs::path & p ) {
 auto e = p.extension().wstring();
 std::transform( e.begin() , e.end() , e.begin() , []( wchar_t c ) {
  return( ( ( c >= L'A' ) && ( c <= L'Z' ) ) ? wchar_t( c - L'A' + L'a' ) :
	  c ); } );
 return( ( e == L".bat" ) || ( e == L".cmd" ) );
 }

/*--------------------------------------------------------------------------*/
/// the output read by the thread, which the thread of run() takes
struct Output {
 HANDLE pipe = nullptr;
 std::mutex mutex;
 std::string text;
 };

/// the body of the thread that reads the output until the end of the pipe
DWORD WINAPI reader( LPVOID data ) {
 auto & o = * static_cast< Output * >( data );
 char buf[ 4096 ];
 DWORD got = 0;
 while( ReadFile( o.pipe , buf , sizeof( buf ) , & got , nullptr ) && got ) {
  std::lock_guard< std::mutex > lock( o.mutex );
  o.text.append( buf , got );
  }
 return( 0 );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*--------------------------- METHODS OF SMSppRunner -----------------------*/
/*--------------------------------------------------------------------------*/

std::vector< std::string > SMSppRunner::environment( void )
{
 std::vector< std::string > env;
 const auto block = GetEnvironmentStringsW();
 if( ! block )
  return( env );
 for( auto e = block ; * e ; e += wcslen( e ) + 1 )
  env.push_back( narrowed( e ) );
 FreeEnvironmentStringsW( block );
 return( env );
 }

/*--------------------------------------------------------------------------*/

fs::path SMSppRunner::search_path( const std::string & name ,
				   const std::vector< std::string > & exts )
{
 const auto runnable = []( const fs::path & p ) {
  std::error_code ec;
  return( fs::is_regular_file( p , ec ) && ( ! batch( p ) ) );
  };
 const fs::path n( widened( name ) );
 if( n.has_parent_path() )
  return( runnable( n ) ? n : fs::path() );
 const auto ext = exts.empty() ? std::vector< std::string >{ ".exe" } : exts;
 const auto path = _wgetenv( L"PATH" );
 if( ( ! path ) || name.empty() )
  return( fs::path() );
 std::wstringstream ss( path );
 for( std::wstring d ; std::getline( ss , d , L';' ) ; ) {
  const fs::path dir( d );
  if( d.empty() || ( ! dir.is_absolute() ) )
   continue;
  for( const auto & e : ext ) {
   auto p = dir / n;
   p += widened( e );
   if( runnable( p ) )
    return( p );
   }
  }
 return( fs::path() );
 }

/*--------------------------------------------------------------------------*/

std::vector< std::string > SMSppRunner::path_extensions( void )
{
 const auto ext = _wgetenv( L"PATHEXT" );
 if( ( ! ext ) || ( ! * ext ) )
  return( std::vector< std::string >{ ".exe" } );
 std::vector< std::string > exts;
 std::wstringstream ss( ext );
 for( std::wstring e ; std::getline( ss , e , L';' ) ; )
  if( ! e.empty() )
   exts.push_back( narrowed( e ) );
 return( exts );
 }

/*--------------------------------------------------------------------------*/

SMSppRunner::Result SMSppRunner::run( const fs::path & program ,
				      const std::vector< std::string > & args ,
				      const Options & options )
{
 Result r;
 const auto fail = [ & r ]( const std::string & what , DWORD err ) {
  r.status = Status::not_started;
  r.error = what + ": error " + std::to_string( err );
  return( r );
  };
 if( batch( program ) )
  return( fail( program.string() + " is run by cmd.exe" , 0 ) );

 // the command line, and the block of the environment
 std::wstring line;
 for( const auto & a : args )
  line += ( line.empty() ? L"" : L" " ) + quoted( widened( a ) );
 const auto env = options.environment.empty() ? environment() :
                                                options.environment;
 std::wstring block;
 for( const auto & e : env )
  block += widened( e ) + L'\0';
 block += L'\0';
 if( env.empty() )
  block += L'\0';

 // the pipe of the output, whose end of the command is inherited, and the
 // null device as its input
 SECURITY_ATTRIBUTES sa{ sizeof( sa ) , nullptr , TRUE };
 HANDLE rh = nullptr , wh = nullptr;
 if( ! CreatePipe( & rh , & wh , & sa , 0 ) )
  return( fail( "CreatePipe" , GetLastError() ) );
 Handle rd( rh ) , wr( wh );
 SetHandleInformation( rd.h , HANDLE_FLAG_INHERIT , 0 );
 Handle nul( CreateFileW( L"NUL" , GENERIC_READ ,
			  FILE_SHARE_READ | FILE_SHARE_WRITE , & sa ,
			  OPEN_EXISTING , 0 , nullptr ) );
 if( ! nul.h )
  return( fail( "NUL" , GetLastError() ) );
 // the standard error: the output, or an inheritable copy of that of the
 // program, or else the null device (e.g., in a program with no console)
 Handle err;
 if( ! options.merge_error ) {
  HANDLE eh = nullptr;
  const auto own = GetStdHandle( STD_ERROR_HANDLE );
  if( own && ( own != INVALID_HANDLE_VALUE ) &&
      DuplicateHandle( GetCurrentProcess() , own , GetCurrentProcess() ,
		       & eh , 0 , TRUE , DUPLICATE_SAME_ACCESS ) )
   err.reset( eh );
  else {
   eh = CreateFileW( L"NUL" , GENERIC_WRITE ,
		     FILE_SHARE_READ | FILE_SHARE_WRITE , & sa , OPEN_EXISTING ,
		     0 , nullptr );
   if( eh != INVALID_HANDLE_VALUE )
    err.reset( eh );
   }
  if( ! err.h )
   return( fail( "NUL" , GetLastError() ) );
  }

 // only these handles are inherited
 SIZE_T size = 0;
 InitializeProcThreadAttributeList( nullptr , 1 , 0 , & size );
 std::unique_ptr< char[] > list( new char[ size ] );
 const auto attrs =
  reinterpret_cast< LPPROC_THREAD_ATTRIBUTE_LIST >( list.get() );
 if( ! InitializeProcThreadAttributeList( attrs , 1 , 0 , & size ) )
  return( fail( "InitializeProcThreadAttributeList" , GetLastError() ) );
 struct Attrs {
  LPPROC_THREAD_ATTRIBUTE_LIST a;
  ~Attrs() { DeleteProcThreadAttributeList( a ); }
  } attrs_guard{ attrs };
 HANDLE inherited[ 3 ] = { wr.h , nul.h , err.h };
 if( ! UpdateProcThreadAttribute( attrs , 0 ,
				  PROC_THREAD_ATTRIBUTE_HANDLE_LIST ,
				  inherited , ( err.h ? 3 : 2 ) * sizeof( HANDLE ) ,
				  nullptr , nullptr ) )
  return( fail( "UpdateProcThreadAttribute" , GetLastError() ) );
 STARTUPINFOEXW si{};
 si.StartupInfo.cb = sizeof( si );
 si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
 si.StartupInfo.hStdInput = nul.h;
 si.StartupInfo.hStdOutput = wr.h;
 si.StartupInfo.hStdError = err.h ? err.h : wr.h;
 si.lpAttributeList = attrs;

 // the job, which kills its processes when it is closed and which none of
 // them can leave
 Handle job( CreateJobObjectW( nullptr , nullptr ) );
 if( ! job.h )
  return( fail( "CreateJobObjectW" , GetLastError() ) );
 JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
 li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
 if( ! SetInformationJobObject( job.h , JobObjectExtendedLimitInformation ,
				& li , sizeof( li ) ) )
  return( fail( "SetInformationJobObject" , GetLastError() ) );

 // started suspended, so that it starts nothing before it is in the job
 PROCESS_INFORMATION pi{};
 if( ! CreateProcessW( program.c_str() , line.data() , nullptr , nullptr ,
		       TRUE , CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT |
		       CREATE_UNICODE_ENVIRONMENT , block.data() , nullptr ,
		       & si.StartupInfo , & pi ) )
  return( fail( program.string() , GetLastError() ) );
 Handle process( pi.hProcess ) , thread( pi.hThread );
 if( ! AssignProcessToJobObject( job.h , process.h ) ) {
  const auto err = GetLastError();
  TerminateProcess( process.h , 1 );
  WaitForSingleObject( process.h , INFINITE );
  return( fail( "AssignProcessToJobObject" , err ) );
  }
 if( options.started && ( ! options.started( long( pi.dwProcessId ) ) ) ) {
  TerminateJobObject( job.h , 1 );
  WaitForSingleObject( process.h , INFINITE );
  r.status = Status::not_started;
  r.error = "refused by the caller once started";
  return( r );
  }
 ResumeThread( thread.h );
 wr.reset();
 nul.reset();
 err.reset();

 // the output, read by a thread of its own
 Output out;
 out.pipe = rd.h;
 Handle readt( CreateThread( nullptr , 0 , reader , & out , 0 , nullptr ) );
 const auto give = [ & ]( void ) {
  std::string text;
  {
   std::lock_guard< std::mutex > lock( out.mutex );
   text.swap( out.text );
   }
  if( options.output && ( ! text.empty() ) )
   options.output( text.data() , text.size() );
  };
 // the job ended, which closes the pipe, and the reader waited for
 const auto finish = [ & ]( void ) {
  TerminateJobObject( job.h , 1 );
  if( readt.h &&
      ( WaitForSingleObject( readt.h , 1000 ) == WAIT_TIMEOUT ) ) {
   CancelSynchronousIo( readt.h );
   WaitForSingleObject( readt.h , INFINITE );
   }
  };

 const auto start = clock_type::now();
 try {
  for( ; ; ) {
   const auto w = WaitForSingleObject( process.h , tick );
   give();
   if( w == WAIT_OBJECT_0 )
    break;
   if( ( options.timeout.count() > 0 ) &&
       ( clock_type::now() - start >= options.timeout ) )
    r.status = Status::timed_out;
   else if( options.stop && options.stop() )
    r.status = Status::stopped;
   if( r.status != Status::unknown ) {
    TerminateJobObject( job.h , 1 );
    WaitForSingleObject( process.h , INFINITE );
    break;
    }
   }
  }
 catch( ... ) {
  finish();
  throw;
  }

 DWORD code = 0;
 if( ( r.status == Status::unknown ) &&
     GetExitCodeProcess( process.h , & code ) ) {
  r.status = Status::exited;
  r.code = int( code );
  }
 finish();
 give();
 return( r );
 }

/*--------------------------------------------------------------------------*/
/*------------------ End File SMSppRunner-windows.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
