/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 *
 *  Small comforts: shortcuts, toasts, taskbar progress, list summaries, search.
 */

#include "theme.h"
#include "widgets.h"
#include "motion.h"

#include <QApplication>
#include <QClipboard>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QShortcut>
#include <QTimer>
#include <QUrl>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shobjidl.h>
#endif

namespace modern
{
double progressIn( const QString& text )
{
	static const QRegularExpression percent( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ;

	auto it = percent.globalMatch( text ) ;

	double m = -1 ;

	while( it.hasNext() ){

		m = qBound( 0.0,it.next().captured( 1 ).toDouble(),100.0 ) ;
	}

	return m ;
}

QString webLink( const QString& text )
{
	auto m = text.trimmed() ;

	// Links copied from chats and documents often come wrapped
	while( m.size() > 1 && QString( "<\"'(" ).contains( m.front() ) && QString( ">\"')" ).contains( m.back() ) ){

		m = m.mid( 1,m.size() - 2 ).trimmed() ;
	}

	if( m.isEmpty() || m.contains( QRegularExpression( "\\s" ) ) ){

		return {} ;
	}

	QUrl url( m,QUrl::StrictMode ) ;

	auto web = url.scheme() == "http" || url.scheme() == "https" ;

	return web && url.isValid() && !url.host().isEmpty() ? m : QString() ;
}

namespace
{
	class Toast : public QWidget
	{
	public:
		Toast( QWidget * host ) : QWidget( host ),m_host( host )
		{
			this->setAttribute( Qt::WA_TransparentForMouseEvents ) ;
			this->hide() ;

			m_fade = new Ease( this,steady,[ this ](){

				if( m_fade->value() <= 0 && m_fade->target() <= 0 ){

					this->hide() ;
				}

				this->update() ;
			} ) ;

			m_timer.setSingleShot( true ) ;

			QObject::connect( &m_timer,&QTimer::timeout,this,[ this ](){ m_fade->to( 0 ) ; } ) ;

			new Watch( host,{ QEvent::Resize },[ this ](){ this->place() ; } ) ;
		}
		void say( const QString& text )
		{
			m_text = text ;

			auto f = this->font() ;

			f.setWeight( QFont::DemiBold ) ;

			this->setFont( f ) ;

			auto width = QFontMetrics( f ).horizontalAdvance( text ) + 40 ;

			this->resize( qMin( width,qMax( 120,m_host->width() - 48 ) ),38 ) ;
			this->place() ;
			this->show() ;
			this->raise() ;
			this->update() ;

			m_fade->to( 1 ) ;
			m_timer.start( 2200 + 25 * static_cast< int >( text.size() ) ) ;
		}
	protected:
		void paintEvent( QPaintEvent * ) override
		{
			const auto& t = tokens() ;

			auto v = m_fade->value() ;

			QPainter p( this ) ;

			p.setRenderHint( QPainter::Antialiasing ) ;
			p.setOpacity( v ) ;
			p.translate( 0,( 1 - v ) * 8 ) ;
			p.setPen( Qt::NoPen ) ;
			p.setBrush( t.text ) ;
			p.drawRoundedRect( QRectF( this->rect() ).adjusted( 0.5,0.5,-0.5,-0.5 ),19,19 ) ;
			p.setPen( t.window ) ;

			auto text = this->fontMetrics().elidedText( m_text,Qt::ElideRight,this->width() - 32 ) ;

			p.drawText( this->rect(),Qt::AlignCenter | Qt::TextSingleLine,text ) ;
		}
	private:
		void place()
		{
			this->move( ( m_host->width() - this->width() ) / 2,m_host->height() - this->height() - 28 ) ;
		}
		QWidget * m_host ;
		Ease * m_fade ;
		QTimer m_timer ;
		QString m_text ;
	} ;

	QPointer< Toast > g_toast ;
}

void toast( const QString& text )
{
	if( g_toast ){

		g_toast->say( text ) ;
	}
}

void closeOnEscape( QWidget * container,QAbstractButton * button )
{
	// Only works while "container" is visible, so hidden dialogs never take the key
	auto e = new QShortcut( QKeySequence( Qt::Key_Escape ),container ) ;

	e->setContext( Qt::WindowShortcut ) ;

	QObject::connect( e,&QShortcut::activated,button,[ button ](){

		if( button->isVisible() && button->isEnabled() ){

			button->click() ;
		}
	} ) ;
}

namespace
{
	// Runs "f" once after a burst of changes: progress reports change cells many times a second
	std::function< void() > later( QObject * parent,int ms,std::function< void() > f )
	{
		auto timer = new QTimer( parent ) ;

		timer->setSingleShot( true ) ;
		timer->setInterval( ms ) ;

		QObject::connect( timer,&QTimer::timeout,parent,std::move( f ) ) ;

		return [ timer ](){

			if( !timer->isActive() ){

				timer->start() ;
			}
		} ;
	}

	void onTableChange( QTableWidget * t,QObject * owner,const std::function< void() >& f )
	{
		auto m = t->model() ;

		QObject::connect( m,&QAbstractItemModel::dataChanged,owner,f ) ;
		QObject::connect( m,&QAbstractItemModel::rowsInserted,owner,f ) ;
		QObject::connect( m,&QAbstractItemModel::rowsRemoved,owner,f ) ;
		QObject::connect( m,&QAbstractItemModel::modelReset,owner,f ) ;
	}
}

QLabel * listSummary( QTableWidget * t,QWidget * parent )
{
	auto label = caption( QString(),parent ) ;

	label->setWordWrap( false ) ;
	label->setSizePolicy( QSizePolicy::Ignored,QSizePolicy::Preferred ) ;
	label->hide() ;

	auto sync = [ t,label ](){

		int total = 0 ;
		int done = 0 ;
		int running = 0 ;
		int failed = 0 ;

		for( int i = 0 ; i < t->rowCount() ; i++ ){

			auto item = t->item( i,1 ) ;

			auto s = item ? item->data( StateRole ).toString() : QString() ;

			// The playlist banner row has no state
			if( s.isEmpty() ){

				continue ;
			}

			total++ ;

			if( s == "Running" ){

				running++ ;

			}else if( s == "FinishedWithSuccess" ){

				done++ ;

			}else if( s == "FinishedWithError" ){

				failed++ ;
			}
		}

		QStringList parts ;

		parts.append( QObject::tr( "%1 of %2 done" ).arg( done ).arg( total ) ) ;

		if( running ){

			parts.append( QObject::tr( "%1 downloading" ).arg( running ) ) ;
		}

		if( failed ){

			parts.append( QObject::tr( "%1 failed" ).arg( failed ) ) ;
		}

		label->setText( parts.join( QString::fromUtf8( "  \xc2\xb7  " ) ) ) ;
		label->setVisible( total > 0 ) ;
	} ;

	onTableChange( t,label,later( label,200,sync ) ) ;

	new Watch( label,{ QEvent::LanguageChange },sync ) ;

	sync() ;

	return label ;
}

QLineEdit * tableFilter( QTableWidget * t,int column,QWidget * parent )
{
	auto edit = new QLineEdit( parent ) ;

	edit->setPlaceholderText( QObject::tr( "Search this folder" ) ) ;
	edit->setAccessibleName( QObject::tr( "Search this folder" ) ) ;
	edit->setClearButtonEnabled( true ) ;
	edit->addAction( icon( "search",tokens().muted ),QLineEdit::LeadingPosition ) ;

	auto apply = [ t,edit,column ]( int first,int last ){

		auto text = edit->text().trimmed() ;

		for( int i = first ; i <= last && i < t->rowCount() ; i++ ){

			auto item = t->item( i,column ) ;

			auto match = text.isEmpty() || ( item && item->text().contains( text,Qt::CaseInsensitive ) ) ;

			t->setRowHidden( i,!match ) ;
		}
	} ;

	QObject::connect( edit,&QLineEdit::textChanged,t,[ t,apply ](){ apply( 0,t->rowCount() - 1 ) ; } ) ;

	// Rows arrive one by one and get their name after they were inserted
	QObject::connect( t->model(),&QAbstractItemModel::dataChanged,edit,[ apply ]( const QModelIndex& a,const QModelIndex& b ){

		apply( a.row(),b.row() ) ;
	} ) ;

	QObject::connect( t->model(),&QAbstractItemModel::rowsInserted,edit,[ apply ]( const QModelIndex&,int a,int b ){

		apply( a,b ) ;
	} ) ;

	auto clear = new QShortcut( QKeySequence( Qt::Key_Escape ),edit ) ;

	clear->setContext( Qt::WidgetShortcut ) ;

	QObject::connect( clear,&QShortcut::activated,edit,&QLineEdit::clear ) ;

	return edit ;
}

namespace
{
	struct Basic
	{
		bool busy = false ;
		double percent = -1 ;
	} ;

	Basic g_basic ;

	std::function< void() > g_progressChanged ;

#ifdef Q_OS_WIN
	// The progress on the taskbar button, also seen while the window is minimized
	class Taskbar
	{
	public:
		~Taskbar()
		{
			if( m_list ){

				m_list->Release() ;
			}
		}
		void set( QWidget * window,int state,double percent )
		{
			if( !m_tried ){

				m_tried = true ;

				void * m = nullptr ;

				if( SUCCEEDED( CoCreateInstance( CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_ITaskbarList3,&m ) ) ){

					m_list = static_cast< ITaskbarList3 * >( m ) ;

					if( FAILED( m_list->HrInit() ) ){

						m_list->Release() ;
						m_list = nullptr ;
					}
				}
			}

			if( !m_list || !window->isVisible() ){

				return ;
			}

			auto hwnd = reinterpret_cast< HWND >( window->winId() ) ;

			const TBPFLAG flags[] = { TBPF_NOPROGRESS,TBPF_INDETERMINATE,TBPF_NORMAL } ;

			if( state != m_state ){

				m_state = state ;

				m_list->SetProgressState( hwnd,flags[ state ] ) ;
			}

			if( state == 2 ){

				m_list->SetProgressValue( hwnd,static_cast< ULONGLONG >( percent * 10 ),1000 ) ;
			}
		}
	private:
		ITaskbarList3 * m_list = nullptr ;
		bool m_tried = false ;
		int m_state = -1 ;
	} ;
#else
	class Taskbar
	{
	public:
		void set( QWidget *,int,double )
		{
		}
	} ;
#endif

	// Everything that is downloading right now, on every page
	class Activity : public QObject
	{
	public:
		Activity( QWidget * window,QTableWidget * batch,QTableWidget * playlist ) :
			QObject( window ),m_window( window ),m_batch( batch ),m_playlist( playlist )
		{
			auto update = later( this,250,[ this ](){ this->update() ; } ) ;

			onTableChange( batch,this,update ) ;
			onTableChange( playlist,this,update ) ;

			g_progressChanged = update ;

			new Watch( window,{ QEvent::Show },update ) ;
		}
		~Activity() override
		{
			g_progressChanged = nullptr ;
		}
	private:
		void update()
		{
			int count = 0 ;
			int known = 0 ;
			double sum = 0 ;

			auto add = [ & ]( double percent ){

				count++ ;

				if( percent >= 0 ){

					known++ ;
					sum += percent ;
				}
			} ;

			for( auto t : { m_batch,m_playlist } ){

				for( int i = 0 ; i < t->rowCount() ; i++ ){

					auto item = t->item( i,1 ) ;

					if( item && item->data( StateRole ).toString() == "Running" ){

						add( progressIn( item->text() ) ) ;
					}
				}
			}

			if( g_basic.busy ){

				add( g_basic.percent ) ;
			}

			auto busy = count > 0 ;

			// Ask for attention when everything is finished while the user looks elsewhere
			if( m_busy && !busy && !m_window->isActiveWindow() ){

				QApplication::alert( m_window ) ;
			}

			m_busy = busy ;

			if( !busy ){

				m_taskbar.set( m_window,0,0 ) ;

			}else if( known == 0 ){

				m_taskbar.set( m_window,1,0 ) ;
			}else{
				// Items without numbers yet count as not started
				m_taskbar.set( m_window,2,qBound( 0.0,sum / count,100.0 ) ) ;
			}
		}
		QWidget * m_window ;
		QTableWidget * m_batch ;
		QTableWidget * m_playlist ;
		Taskbar m_taskbar ;
		bool m_busy = false ;
	} ;

	class ShortcutSheet
	{
	public:
		static QWidget * build( QWidget * host )
		{
			auto trigger = new QWidget( host ) ;

			trigger->hide() ;

			auto dialog = overlay( host,trigger,500 ) ;

			auto m = new QVBoxLayout( dialog ) ;

			m->setContentsMargins( 26,22,26,22 ) ;
			m->setSpacing( 14 ) ;

			auto title = new QLabel( QObject::tr( "Keyboard shortcuts" ),dialog ) ;

			title->setProperty( "modern","section" ) ;

			m->addWidget( title ) ;

			auto grid = new QGridLayout() ;

			grid->setHorizontalSpacing( 18 ) ;
			grid->setVerticalSpacing( 9 ) ;
			grid->setColumnStretch( 1,1 ) ;

			const QList< QPair< QString,QString > > keys = {
				{ "Ctrl+1 - 6",QObject::tr( "Go to a page" ) },
				{ "Ctrl+L",QObject::tr( "Go to the link box" ) },
				{ "Ctrl+V",QObject::tr( "Paste a copied link, from anywhere" ) },
				{ "Enter",QObject::tr( "Start the download" ) },
				{ "Ctrl+F",QObject::tr( "Search the library" ) },
				{ "Ctrl+,",QObject::tr( "Open settings" ) },
				{ "Ctrl+S",QObject::tr( "Save settings" ) },
				{ "Esc",QObject::tr( "Close a dialog" ) },
				{ "Alt+Left",QObject::tr( "Back to the previous page" ) },
				{ "F1",QObject::tr( "Show this list" ) } } ;

			for( int i = 0 ; i < keys.size() ; i++ ){

				auto key = new QLabel( keys[ i ].first,dialog ) ;

				key->setProperty( "modern","key" ) ;
				key->setAlignment( Qt::AlignCenter ) ;

				auto what = new QLabel( keys[ i ].second,dialog ) ;

				what->setWordWrap( true ) ;

				grid->addWidget( key,i,0 ) ;
				grid->addWidget( what,i,1 ) ;
			}

			m->addLayout( grid ) ;

			auto close = new QPushButton( QObject::tr( "Close" ),dialog ) ;

			setRole( close,Role::Secondary ) ;

			QObject::connect( close,&QPushButton::clicked,trigger,&QWidget::hide ) ;

			closeOnEscape( dialog,close ) ;

			auto row = new QHBoxLayout() ;

			row->addStretch() ;
			row->addWidget( close ) ;

			m->addSpacing( 4 ) ;
			m->addLayout( row ) ;

			return trigger ;
		}
	} ;

	// The mouse back button and Alt+Left go to the page that was open before
	class History : public QObject
	{
	public:
		History( QTabWidget * pages ) : QObject( pages ),m_pages( pages ),m_current( pages->currentIndex() )
		{
			QObject::connect( pages,&QTabWidget::currentChanged,this,[ this ]( int i ){

				if( !m_goingBack && m_current >= 0 && m_current != i ){

					m_back.append( m_current ) ;

					if( m_back.size() > 20 ){

						m_back.removeFirst() ;
					}
				}

				m_current = i ;
			} ) ;

			qApp->installEventFilter( this ) ;
		}
		void back()
		{
			if( m_back.isEmpty() ){

				return ;
			}

			m_goingBack = true ;

			m_pages->setCurrentIndex( m_back.takeLast() ) ;

			m_goingBack = false ;
		}
		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( e->type() == QEvent::MouseButtonPress && static_cast< QMouseEvent * >( e )->button() == Qt::BackButton ){

				auto w = qobject_cast< QWidget * >( o ) ;

				if( w && w->window() == m_pages->window() ){

					this->back() ;

					return true ;
				}
			}

			return false ;
		}
	private:
		QTabWidget * m_pages ;
		QList< int > m_back ;
		int m_current ;
		bool m_goingBack = false ;
	} ;
}

void reportBasicProgress( bool busy,double percent )
{
	if( g_basic.busy == busy && qFuzzyCompare( g_basic.percent + 2,percent + 2 ) ){

		return ;
	}

	g_basic = { busy,percent } ;

	if( g_progressChanged ){

		g_progressChanged() ;
	}
}

void installExtras( QWidget * window,QTabWidget * pages,QTableWidget * batch,QTableWidget * playlist,
		    const QList< QLineEdit * >& links,const QList< QAbstractButton * >& adds )
{
	auto host = pages->parentWidget() ;

	g_toast = new Toast( host ) ;

	new Activity( window,batch,playlist ) ;

	auto history = new History( pages ) ;

	auto sheet = ShortcutSheet::build( host ) ;

	auto shortcut = [ window ]( const QKeySequence& key,std::function< void() > f ){

		auto e = new QShortcut( key,window ) ;

		e->setContext( Qt::WindowShortcut ) ;

		QObject::connect( e,&QShortcut::activated,window,std::move( f ) ) ;

		return e ;
	} ;

	// The link box of the page that is open, the first page has the default one
	auto linkPage = [ pages,links ](){

		auto i = pages->currentIndex() ;

		if( i < 0 || i >= links.size() ){

			pages->setCurrentIndex( 0 ) ;

			i = 0 ;
		}

		return i ;
	} ;

	shortcut( QKeySequence( Qt::Key_F1 ),[ sheet ](){ sheet->setVisible( sheet->isHidden() ) ; } ) ;

	shortcut( QKeySequence( "Ctrl+," ),[ pages ](){ pages->setCurrentIndex( 4 ) ; } ) ;

	shortcut( QKeySequence( "Alt+Left" ),[ history ](){ history->back() ; } ) ;

	shortcut( QKeySequence( "Ctrl+L" ),[ links,linkPage ](){

		auto e = links[ linkPage() ] ;

		if( e->isVisible() && e->isEnabled() ){

			e->setFocus( Qt::ShortcutFocusReason ) ;
			e->selectAll() ;
		}
	} ) ;

	// Text boxes keep their own Ctrl+V, this one only runs while none of them has the focus
	shortcut( QKeySequence::Paste,[ pages,links,adds ](){

		auto i = pages->currentIndex() ;

		if( i < 0 || i >= links.size() ){

			return ;
		}

		auto link = webLink( QApplication::clipboard()->text() ) ;

		auto e = links[ i ] ;

		if( !e->isVisible() || !e->isEnabled() ){

			return ;
		}

		if( link.isEmpty() ){

			toast( QObject::tr( "Copy a link first" ) ) ;

			return ;
		}

		e->setText( link ) ;
		e->setFocus( Qt::ShortcutFocusReason ) ;

		auto add = adds.value( i ) ;

		if( add && add->isVisible() && add->isEnabled() ){

			add->click() ;

			toast( QObject::tr( "Added to the list" ) ) ;
		}
	} ) ;
}
}
